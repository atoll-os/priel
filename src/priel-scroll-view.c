/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-scroll-view-private.h"

#include <adwaita.h>
#include <math.h>

#include "ebb-fling.h"
#include "ebb-edge-damp.h"
#include "ebb-preset.h"
#include "ebb-velocity.h"
#include "priel-adwaita-preset.h"
#include "priel-stylesheet-private.h"

/**
 * PrielScrollView:
 *
 * A scrolling view that moves like a phone.
 *
 * A scroll view scrolls its [property@Priel.ScrollView:child] the way a phone does. Under a finger
 * the content keeps moving after the release, and past the end it gives way and springs back.
 * Keyboard, mouse wheel, touchpad and scrollbars behave exactly as in a
 * [class@Gtk.ScrolledWindow], which the view uses inside.
 *
 * Use it in place of a `GtkScrolledWindow` around a list on a touch screen. Read and set the
 * position through [property@Priel.ScrollView:vadjustment]. To load more at the end, connect to
 * [signal@Priel.ScrollView::edge-reached]. A [class@Priel.RefreshView] goes around the scroll
 * view, not inside it.
 *
 * The view draws no background. Past the end the content moves away and what is behind the view
 * shows, so give the view's parent the background the list should have.
 *
 * A touchpad scroll keeps the curve and the glow of `GtkScrolledWindow`. Only a touch gets the
 * fling and the band.
 *
 * # CSS nodes
 *
 * ```
 * scroll-view
 * ╰── scrolledwindow
 *     ├── <child>
 *     ├── scrollbar…
 *     ├── overshoot.top…
 *     ╰── undershoot…
 * ```
 *
 * The view has no style class of its own. It copies the four classes `undershoot-top`,
 * `undershoot-bottom`, `undershoot-start` and `undershoot-end` from itself to the inner
 * `scrolledwindow`, which draws the shadow from them.
 *
 * # Accessibility
 *
 * `PrielScrollView` uses the `GTK_ACCESSIBLE_ROLE_GENERIC` role. The scroll actions are the
 * scrollbars of the inner window, as in a `GtkScrolledWindow`.
 */

typedef enum {
  DRAG_IDLE,
  DRAG_PENDING,
  DRAG_CLAIMED,
  DRAG_IGNORED,
} DragState;

typedef struct
{
  gboolean       may;
  GtkAdjustment *adj;
  EbbVelocity    velocity;

  /* The drag: u = base - sign * (travel - offset), clamped for the adjustment. */
  double base;
  double offset;
  double travel;

  /* The displacement of the internal window along this axis, px, down and right positive. */
  double disp;
  int    over_sign;
  double held;

  /* The value the view last wrote. What the child's own layout made of it is in the adjustment,
   * and the difference is the part of the position the child could not hold, which the
   * displacement carries instead (see dropped_value). */
  double want;
  /* What the last allocation carried for the child, px: part of the pane's translation, and the
   * part of it that moves the content without moving the viewport. */
  double carry;

  gboolean flinging;
  EbbFling fling;
  gint64   t0;
  double   elapsed;
  double   origin;

  AdwAnimation     *anim;
  PrielScrollMotion anim_kind;
} Axis;

struct _PrielScrollView
{
  GtkWidget parent_instance;

  GtkWidget *window;
  GtkWidget *child;

  GtkGesture         *drag;
  GtkGesture         *long_press;
  GtkEventController *scroll;
  EbbScrollPreset     preset;
  Axis                axes[2];
  DragState           drag_state;
  double              threshold;
  gboolean            allow_mouse_drag;
  gboolean            writing;
  gboolean            in_frame;
  gboolean            touch_pointer;
  gboolean            hover_stale;
  guint               hover_visits;
  guint               tick_id;
  double              last_event_ms;
  double              last_pos[2];

  GWeakRef press_widget;
  gboolean press_active;
  gboolean press_delayed;
  guint    press_delay_id;
  guint    press_flash_id;
};

enum {
  PROP_0,
  PROP_CHILD,
  PROP_HADJUSTMENT,
  PROP_VADJUSTMENT,
  PROP_HSCROLLBAR_POLICY,
  PROP_VSCROLLBAR_POLICY,
  PROP_PROPAGATE_NATURAL_WIDTH,
  PROP_PROPAGATE_NATURAL_HEIGHT,
  PROP_OVERLAY_SCROLLING,
  PROP_ALLOW_MOUSE_DRAG,
  N_PROPS
};

enum {
  SIGNAL_EDGE_REACHED,
  SIGNAL_EDGE_OVERSHOT,
  N_SIGNALS
};

static GParamSpec *props[N_PROPS];
static guint       signals[N_SIGNALS];

static GtkBuildableIface *parent_buildable_iface;

static void priel_scroll_view_buildable_init (GtkBuildableIface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielScrollView, priel_scroll_view, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_BUILDABLE, priel_scroll_view_buildable_init))

#define H GTK_ORIENTATION_HORIZONTAL
#define V GTK_ORIENTATION_VERTICAL

/* ---- geometry ---- */

/* +1 when the adjustment grows against the finger's direction, -1 when it grows with it. */
static double
direction (PrielScrollView *self,
           int              a)
{
  return a == H && gtk_widget_get_direction (GTK_WIDGET (self)) == GTK_TEXT_DIR_RTL ? -1 : 1;
}

static double
extent (PrielScrollView *self,
        int              a)
{
  return a == H ? gtk_widget_get_width (GTK_WIDGET (self)) : gtk_widget_get_height (GTK_WIDGET (self));
}

/* Device pixels per logical pixel on the screen the view is on; 1 until it has a surface.
 *
 * PRIEL_DEVICE_SCALE overrides it in builds that are not release or minsize
 * (PRIEL_MEASUREMENT_KNOBS, src/meson.build); a shipped library never reads the variable. It is how
 * a measurement reaches the grid of a screen it is not running on: a headless compositor draws one device pixel per logical pixel, so a trace
 * replayed under one cannot show what a phone at scale 3 puts on screen -- the figure the whole
 * measurement is about (libspongy keeps SPONGY_DENSITY for the same reason). This is the only
 * place the scale is read, so nothing else changes with it. */
static double
device_scale (PrielScrollView *self)
{
  static double forced = -1;
  GtkNative    *native;
  GdkSurface   *surface;
  double        scale;

  if (forced < 0) {
#ifdef PRIEL_MEASUREMENT_KNOBS
    const char *env = g_getenv ("PRIEL_DEVICE_SCALE");

    forced = env != NULL ? g_ascii_strtod (env, NULL) : 0;
    if (!isfinite (forced) || forced < 0)
      forced = 0;
#else
    forced = 0;
#endif
  }
  if (forced > 0)
    return forced;

  native = gtk_widget_get_native (GTK_WIDGET (self));
  surface = native != NULL ? gtk_native_get_surface (native) : NULL;
  scale = surface != NULL ? gdk_surface_get_scale (surface) : 0;

  return scale > 0 ? scale : 1;
}

/* A translation on the device pixel grid: the finest step the screen has, and the coarsest that
 * still leaves a glyph on a whole device pixel and therefore sharp. */
static double
on_device_grid (double v,
                double scale)
{
  return round (v * scale) / scale;
}

/* Displacement of an overdrag of x px. */
static double
band (PrielScrollView *self,
      int              a,
      double           x)
{
  double d = extent (self, a);

  if (d <= 0 || x <= 0)
    return 0;
  return d * ebb_edge_damp (x / d);
}

/* The overdrag that has the displacement d. */
static double
band_inverse (PrielScrollView *self,
              int              a,
              double           d)
{
  double extent_px = extent (self, a);

  if (extent_px <= 0 || d <= 0)
    return 0;
  return extent_px * ebb_edge_damp_inverse (d / extent_px);
}

static double
band_slope (PrielScrollView *self,
            int              a,
            double           x)
{
  double d = extent (self, a);

  if (d <= 0)
    return 0;
  return ebb_edge_damp_slope (x / d);
}

static double
value_low (Axis *ax)
{
  return gtk_adjustment_get_lower (ax->adj);
}

static double
value_high (Axis *ax)
{
  return MAX (gtk_adjustment_get_lower (ax->adj),
              gtk_adjustment_get_upper (ax->adj) - gtk_adjustment_get_page_size (ax->adj));
}

static gboolean
axis_may_scroll (PrielScrollView *self,
                 int              a)
{
  Axis         *ax = &self->axes[a];
  GtkPolicyType policy;

  if (a == H)
    gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (self->window), &policy, NULL);
  else
    gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (self->window), NULL, &policy);

  return policy != GTK_POLICY_NEVER && value_high (ax) > value_low (ax);
}

static void
write_value (PrielScrollView *self,
             int              a,
             double           value)
{
  self->writing = TRUE;
  gtk_adjustment_set_value (self->axes[a].adj, value);
  /* Read back, so the adjustment's own clamping counts as what the view asked for and only what
   * the child drops is left over. */
  self->axes[a].want = gtk_adjustment_get_value (self->axes[a].adj);
  self->writing = FALSE;

  /* The child moves the content by relaying itself out, which the view is not part of. It has to
   * lay itself out too, because what the child drops is carried in the view's own translation. */
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

/* What the child's own layout dropped from the value the view wrote, in value units. A GtkListView
 * re-derives the value from its anchor row in every allocation and writes back a whole pixel, so
 * on a screen at scale 3 the content stops in steps of three device pixels and a decelerating
 * curve arrives with its steps out of order (1 2 1 1 where it was written 1.4 1.2 1.0 0.8).
 *
 * Bounded, and the bound is the point: a list view that re-anchors on a row whose size it had only
 * estimated moves the value for a reason, and that position is the child's to own. Only what is
 * small enough to be the child's rounding is taken back. */
static double
dropped_value (PrielScrollView *self,
               int              a)
{
  Axis  *ax = &self->axes[a];
  double dropped;

  if (ax->adj == NULL)
    return 0;

  dropped = ax->want - gtk_adjustment_get_value (ax->adj);
  if (!isfinite (dropped) || fabs (dropped) > self->preset.child_quantise_px)
    return 0;
  return dropped;
}

/* Where the content is drawn, as a scroll value: the child's value plus what the view carries for
 * it. Every position the engine starts from is this one, never the child's own, or the content
 * would jump by what was carried the moment a finger lands or a fling begins. */
static double
content_value (PrielScrollView *self,
               int              a)
{
  return gtk_adjustment_get_value (self->axes[a].adj) + dropped_value (self, a);
}

/* What the dropped value is worth as a displacement of the window: the content has to move the way
 * the missing value would have moved it. */
static double
content_remainder (PrielScrollView *self,
                   int              a)
{
  return -direction (self, a) * dropped_value (self, a);
}

static GtkPositionType
edge_for (PrielScrollView *self,
          int              a,
          int              over_sign)
{
  if (a == V)
    return over_sign < 0 ? GTK_POS_TOP : GTK_POS_BOTTOM;

  /* Left and right by the text direction, as the stock signals. */
  if (direction (self, H) > 0)
    return over_sign < 0 ? GTK_POS_LEFT : GTK_POS_RIGHT;
  return over_sign < 0 ? GTK_POS_RIGHT : GTK_POS_LEFT;
}

static void
set_displacement (PrielScrollView *self,
                  int              a,
                  double           disp,
                  int              over_sign)
{
  Axis *ax = &self->axes[a];
  int   old_sign = ax->disp != 0 ? ax->over_sign : 0;

  if (disp == ax->disp && over_sign == ax->over_sign)
    return;

  ax->disp = disp;
  ax->over_sign = disp != 0 ? over_sign : 0;
  gtk_widget_queue_allocate (GTK_WIDGET (self));

  if (disp != 0 && ax->over_sign != 0 && ax->over_sign != old_sign)
    g_signal_emit (self, signals[SIGNAL_EDGE_OVERSHOT], 0, edge_for (self, a, ax->over_sign));
}

static void
set_overdrag (PrielScrollView *self,
              int              a,
              double           over)
{
  int sign = over < 0 ? -1 : over > 0 ? 1
                                      : 0;

  set_displacement (self, a, -direction (self, a) * sign * band (self, a, fabs (over)), sign);
}

/* The overdrag the displacement stands for, signed in the adjustment's terms. */
static double
current_overdrag (PrielScrollView *self,
                  int              a)
{
  Axis *ax = &self->axes[a];

  if (ax->disp == 0)
    return 0;
  return ax->over_sign * band_inverse (self, a, fabs (ax->disp));
}

/* ---- motion ---- */

static gboolean
animations_enabled (PrielScrollView *self)
{
  gboolean enabled = TRUE;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-enable-animations", &enabled, NULL);
  return enabled;
}

static void
stop_anim (PrielScrollView *self,
           int              a)
{
  Axis *ax = &self->axes[a];

  if (ax->anim) {
    adw_animation_pause (ax->anim);
    g_clear_object (&ax->anim);
  }
  ax->anim_kind = PRIEL_SCROLL_MOTION_NONE;
}

static void
stop_fling (PrielScrollView *self,
            int              a)
{
  self->axes[a].flinging = FALSE;
}

static void
spring_value_cb (double   value,
                 gpointer user_data)
{
  gpointer        *data = user_data;
  PrielScrollView *self = data[0];
  int              a = GPOINTER_TO_INT (data[1]);

  set_displacement (self, a, value, self->axes[a].over_sign);
}

static void
spring_done_cb (AdwAnimation *animation G_GNUC_UNUSED,
                gpointer                user_data)
{
  gpointer        *data = user_data;
  PrielScrollView *self = data[0];
  int              a = GPOINTER_TO_INT (data[1]);

  self->axes[a].anim_kind = PRIEL_SCROLL_MOTION_NONE;
  set_displacement (self, a, 0, 0);
}

/* The two springs of docs/design/scroll-view.md: M4 (spring back, clamped) and M5 (bounce, not
 * clamped, from 0 to 0). */
static void
start_spring (PrielScrollView  *self,
              int               a,
              PrielScrollMotion kind,
              double            velocity)
{
  Axis               *ax = &self->axes[a];
  AdwAnimationTarget *target;
  gpointer           *data;
  AdwSpringAnimation *spring;
  gboolean            bounce = kind == PRIEL_SCROLL_MOTION_BOUNCE;

  stop_anim (self, a);

  if (bounce) {
    if (!animations_enabled (self) || !gtk_widget_get_mapped (GTK_WIDGET (self)) || fabs (velocity) < 1)
      return;
  } else if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || fabs (ax->disp) < 0.01) {
    set_displacement (self, a, 0, 0);
    return;
  }

  data = g_new (gpointer, 2);
  data[0] = self;
  data[1] = GINT_TO_POINTER (a);
  target = adw_callback_animation_target_new (spring_value_cb, data, g_free);
  spring = ADW_SPRING_ANIMATION (adw_spring_animation_new (GTK_WIDGET (self), ax->disp, 0,
                                                           adw_spring_params_new (self->preset.edge_spring_ratio, 1, self->preset.edge_spring_stiffness), target));
  adw_spring_animation_set_clamp (spring, !bounce);
  adw_spring_animation_set_epsilon (spring, bounce ? 0.0001 : 0.001);
  adw_spring_animation_set_initial_velocity (spring, velocity);
  ax->anim = ADW_ANIMATION (spring);
  ax->anim_kind = kind;
  g_signal_connect (ax->anim, "done", G_CALLBACK (spring_done_cb), data);
  adw_animation_play (ax->anim);
}

static void
scroll_to_value_cb (double   value,
                    gpointer user_data)
{
  gpointer        *data = user_data;
  PrielScrollView *self = data[0];

  write_value (self, GPOINTER_TO_INT (data[1]), value);
}

static void
scroll_to_done_cb (AdwAnimation *animation G_GNUC_UNUSED,
                   gpointer                user_data)
{
  gpointer        *data = user_data;
  PrielScrollView *self = data[0];

  self->axes[GPOINTER_TO_INT (data[1])].anim_kind = PRIEL_SCROLL_MOTION_NONE;
}

static gboolean
reduced_motion (PrielScrollView *self)
{
  int value = 0;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-interface-reduced-motion", &value, NULL);
  return value == GTK_REDUCED_MOTION_REDUCE;
}

static void
settle_axis (PrielScrollView *self,
             int              a,
             double           velocity)
{
  Axis *ax = &self->axes[a];

  ax->held = 0;
  if (ax->disp == 0)
    return;
  start_spring (self, a, PRIEL_SCROLL_MOTION_SPRING_BACK, velocity * band_slope (self, a, fabs (current_overdrag (self, a))));
}

static gboolean
tick_cb (GtkWidget         *widget,
         GdkFrameClock     *clock,
         gpointer user_data G_GNUC_UNUSED)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (widget);
  gint64           now = gdk_frame_clock_get_frame_time (clock);
  gboolean         any = FALSE;

  for (int a = 0; a < 2; a++) {
    Axis  *ax = &self->axes[a];
    double t, target, lo, hi;

    if (!ax->flinging)
      continue;

    /* The release came in after the last frame, so this frame already shows one interval of the
     * curve. Starting the clock at this frame showed t = 0: a frame standing still between the
     * finger's last step and the coast's first. */
    if (ax->t0 == 0) {
      gint64 interval = 0;

      gdk_frame_clock_get_refresh_info (clock, now, &interval, NULL);
      ax->t0 = now - (interval > 0 ? interval : G_USEC_PER_SEC / 60);
    }
    t = (now - ax->t0) / 1000.0;
    ax->elapsed = t;
    target = ax->origin - direction (self, a) * ebb_fling_value_at (&ax->fling, t);
    lo = value_low (ax);
    hi = value_high (ax);

    if (target < lo || target > hi) {
      double velocity = ebb_fling_velocity_at (&ax->fling, t);

      write_value (self, a, target < lo ? lo : hi);
      ax->flinging = FALSE;
      ax->over_sign = target < lo ? -1 : 1;
      start_spring (self, a, PRIEL_SCROLL_MOTION_BOUNCE, velocity);
      /* No bounce under animations off: the end has no cue and no edge-overshot. */
      if (!ax->anim)
        ax->over_sign = 0;
      continue;
    }

    write_value (self, a, target);
    if (t >= ebb_fling_duration (&ax->fling))
      ax->flinging = FALSE;
    else
      any = TRUE;
  }

  if (!any) {
    self->tick_id = 0;
    return G_SOURCE_REMOVE;
  }
  return G_SOURCE_CONTINUE;
}

static void
ensure_tick (PrielScrollView *self)
{
  if (!self->tick_id)
    self->tick_id = gtk_widget_add_tick_callback (GTK_WIDGET (self), tick_cb, NULL, NULL);
}

static void
start_fling (PrielScrollView *self,
             int              a,
             double           velocity)
{
  Axis *ax = &self->axes[a];

  stop_anim (self, a);
  ebb_fling_init (&ax->fling, self->preset.fling_friction, self->preset.fling_ppi);
  ebb_fling_start (&ax->fling, velocity);
  ax->flinging = TRUE;
  ax->t0 = 0;
  ax->elapsed = 0;
  ax->origin = content_value (self, a);
  ensure_tick (self);
}

static void
stop_all (PrielScrollView *self,
          gboolean         clear_disp)
{
  for (int a = 0; a < 2; a++) {
    self->axes[a].held = 0;
    stop_fling (self, a);
    stop_anim (self, a);
    if (clear_disp)
      set_displacement (self, a, 0, 0);
  }
}

static PrielScrollMotion
motion_of (PrielScrollView *self,
           int              a)
{
  Axis *ax = &self->axes[a];

  if (self->drag_state == DRAG_CLAIMED && ax->may)
    return PRIEL_SCROLL_MOTION_DRAG;
  if (ax->flinging)
    return PRIEL_SCROLL_MOTION_FLING;
  if (ax->anim && adw_animation_get_state (ax->anim) == ADW_ANIMATION_PLAYING)
    return ax->anim_kind;
  return PRIEL_SCROLL_MOTION_NONE;
}

static gboolean
anything_moving (PrielScrollView *self)
{
  for (int a = 0; a < 2; a++)
    if (self->axes[a].flinging || self->axes[a].disp != 0 ||
        (self->axes[a].anim && adw_animation_get_state (self->axes[a].anim) == ADW_ANIMATION_PLAYING))
      return TRUE;
  return FALSE;
}

/* ---- hover of a touch ---- */

/* GDK's Wayland backend emulates a pointer for the first touch: it sends an enter at the touch
 * point just before the touch begins and, after the lift, no leave. GTK takes it for a mouse that
 * arrived, so the row under the finger gets :hover and keeps it through the scroll and after it,
 * until the next pointer motion. The enter comes before the touch does, so nothing in this widget
 * can stop it; the flag is taken off the content as the touch begins and again as it ends. A mouse
 * keeps its hover: only a touchscreen sequence clears.
 *
 * GTK crosses the pointer into the whole chain from the toplevel down to the widget under it, so
 * a widget without :hover has no hovered descendant and the walk stops there: it follows the one
 * chain, not the content. A list that holds every row as a widget has thousands, and walking all
 * of them cost ~12 ms on a OnePlus 6T in the frame that held the touch, and again on release. */
static void
unhover (PrielScrollView *self,
         GtkWidget       *widget)
{
  self->hover_visits++;
  if (!(gtk_widget_get_state_flags (widget) & GTK_STATE_FLAG_PRELIGHT))
    return;
  gtk_widget_unset_state_flags (widget, GTK_STATE_FLAG_PRELIGHT);
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c))
    unhover (self, c);
}

static void
touch_hover_clear (PrielScrollView *self,
                   GtkGesture      *gesture)
{
  GdkDevice *device = gtk_gesture_get_device (gesture);

  if (!self->child || !device || gdk_device_get_source (device) != GDK_SOURCE_TOUCHSCREEN)
    return;
  self->touch_pointer = TRUE;
  unhover (self, self->child);
}

/* The emulated pointer is never told the touch is over, so GTK keeps it as the pointer focus. When
 * the list recycles the row it entered, GTK picks again at the stored point and sends a crossing
 * (gtkwindow.c, gtk_window_update_pointer_focus_on_state_change): the row now under that point is
 * hovered in the middle of a fling, and the flag rides the content until the next crossing. The
 * crossing sets :hover on the whole chain from the toplevel down, this view included and before the
 * row, so the view only notes that it happened and the frame takes the flag off before anything is
 * styled or painted. It costs one walk of the content per crossing, and a crossing needs the
 * focused row to leave the window: once per screenful, never per frame. A mouse moving ends the
 * mode and keeps its hover. */
static void
state_flags_changed (GtkWidget    *widget,
                     GtkStateFlags old)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (widget);

  GTK_WIDGET_CLASS (priel_scroll_view_parent_class)->state_flags_changed (widget, old);
  if (self->touch_pointer && !(old & GTK_STATE_FLAG_PRELIGHT) &&
      (gtk_widget_get_state_flags (widget) & GTK_STATE_FLAG_PRELIGHT))
    self->hover_stale = TRUE;
}

static void
pointer_motion_cb (GtkEventControllerMotion *controller,
                   double x                  G_GNUC_UNUSED,
                   double y                  G_GNUC_UNUSED,
                   PrielScrollView          *self)
{
  GdkEvent  *event = gtk_event_controller_get_current_event (GTK_EVENT_CONTROLLER (controller));
  GdkDevice *device = gtk_event_controller_get_current_event_device (GTK_EVENT_CONTROLLER (controller));

  if (device && gdk_device_get_source (device) != GDK_SOURCE_TOUCHSCREEN &&
      !(event && gdk_event_get_pointer_emulated (event)))
    self->touch_pointer = FALSE;
}

/* ---- press feedback ---- */

static void
press_chain (PrielScrollView *self,
             gboolean         set)
{
  GtkWidget *w = g_weak_ref_get (&self->press_widget);
  GtkWidget *start = w;

  for (; w && w != GTK_WIDGET (self); w = gtk_widget_get_parent (w)) {
    if (set)
      gtk_widget_set_state_flags (w, GTK_STATE_FLAG_ACTIVE, FALSE);
    else
      gtk_widget_unset_state_flags (w, GTK_STATE_FLAG_ACTIVE);
  }
  if (start)
    g_object_unref (start);
}

static void
press_forget (PrielScrollView *self)
{
  g_clear_handle_id (&self->press_delay_id, g_source_remove);
  self->press_delayed = FALSE;
  if (self->press_active) {
    g_weak_ref_set (&self->press_widget, NULL);
    self->press_active = FALSE;
  }
}

static gboolean
press_delay_cb (PrielScrollView *self)
{
  self->press_delay_id = 0;
  self->press_delayed = TRUE;
  press_chain (self, TRUE);
  return G_SOURCE_REMOVE;
}

static gboolean
press_flash_cb (PrielScrollView *self)
{
  self->press_flash_id = 0;
  press_chain (self, FALSE);
  g_weak_ref_set (&self->press_widget, NULL);
  self->press_active = FALSE;
  return G_SOURCE_REMOVE;
}

static void
press_begin (PrielScrollView *self,
             double           x,
             double           y)
{
  GtkWidget *w = gtk_widget_pick (GTK_WIDGET (self), x, y, GTK_PICK_DEFAULT);

  if (self->press_flash_id) {
    g_clear_handle_id (&self->press_flash_id, g_source_remove);
    press_chain (self, FALSE);
  }
  if (!w || w == GTK_WIDGET (self))
    return;

  g_weak_ref_set (&self->press_widget, w);
  self->press_active = TRUE;
  press_chain (self, FALSE);
  self->press_delay_id = g_timeout_add ((guint) self->preset.press_delay_ms, G_SOURCE_FUNC (press_delay_cb), self);
}

/* A touch the view claims at once, on a coast it catches, never reaches press_begin. GTK's implicit
 * grab has set :active on the row under the finger all the same (gtkwindow.c, set_widget_active_state),
 * and nothing else would take it off. */
static void
press_strip (PrielScrollView *self,
             double           x,
             double           y)
{
  GtkWidget *w = gtk_widget_pick (GTK_WIDGET (self), x, y, GTK_PICK_DEFAULT);

  if (self->press_flash_id) {
    g_clear_handle_id (&self->press_flash_id, g_source_remove);
    press_chain (self, FALSE);
  }
  for (; w && w != GTK_WIDGET (self); w = gtk_widget_get_parent (w))
    gtk_widget_unset_state_flags (w, GTK_STATE_FLAG_ACTIVE);
}

/* The view claims: a list that scrolls shows no pressed row. */
static void
press_claim (PrielScrollView *self)
{
  if (!self->press_active)
    return;
  press_chain (self, FALSE);
  press_forget (self);
}

/* The view denies: the rest is stock. */
static void
press_deny (PrielScrollView *self)
{
  if (!self->press_active)
    return;
  press_chain (self, TRUE);
  press_forget (self);
}

/* Another gesture claims: the touch is no tap, the flags stay removed. */
static void
press_cancel (PrielScrollView *self)
{
  press_forget (self);
}

/* A release before the claim: a quick tap still shows. */
static void
press_release (PrielScrollView *self)
{
  if (!self->press_active)
    return;
  if (self->press_delayed) {
    press_forget (self);
    return;
  }
  g_clear_handle_id (&self->press_delay_id, g_source_remove);
  press_chain (self, TRUE);
  self->press_flash_id = g_timeout_add ((guint) self->preset.press_flash_ms, G_SOURCE_FUNC (press_flash_cb), self);
}

/* ---- gesture ---- */

static void
note_event (PrielScrollView *self,
            guint32          time)
{
  self->last_event_ms = time;
}

static void
apply_drag (PrielScrollView *self,
            double           dx,
            double           dy)
{
  double delta[2] = { dx, dy };

  for (int a = 0; a < 2; a++) {
    Axis  *ax = &self->axes[a];
    double u, lo, hi, clamped;

    if (!ax->may)
      continue;

    ax->travel = delta[a] - ax->offset;
    u = ax->base - direction (self, a) * ax->travel;
    lo = value_low (ax);
    hi = value_high (ax);
    clamped = CLAMP (u, lo, hi);
    write_value (self, a, clamped);
    set_overdrag (self, a, u - clamped);
  }
}

static gboolean
hit_scrollbar (PrielScrollView *self,
               double           x,
               double           y)
{
  GtkWidget *w = gtk_widget_pick (GTK_WIDGET (self), x, y, GTK_PICK_DEFAULT);
  GtkWidget *bars[2] = {
    gtk_scrolled_window_get_hscrollbar (GTK_SCROLLED_WINDOW (self->window)),
    gtk_scrolled_window_get_vscrollbar (GTK_SCROLLED_WINDOW (self->window)),
  };

  for (; w && w != GTK_WIDGET (self); w = gtk_widget_get_parent (w))
    if (w == bars[0] || w == bars[1])
      return TRUE;
  return FALSE;
}

static void
drag_begin_cb (GtkGestureDrag  *gesture,
               double           x,
               double           y,
               PrielScrollView *self)
{
  guint32  time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));
  int      threshold = 0;
  gboolean catching;

  self->drag_state = DRAG_IDLE;
  for (int a = 0; a < 2; a++) {
    self->axes[a].may = axis_may_scroll (self, a);
    self->axes[a].travel = 0;
    self->axes[a].offset = 0;
    self->last_pos[a] = 0;
  }

  if ((!self->axes[H].may && !self->axes[V].may) || hit_scrollbar (self, x, y)) {
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
    return;
  }

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-dnd-drag-threshold", &threshold, NULL);
  self->threshold = threshold;
  note_event (self, time);

  touch_hover_clear (self, GTK_GESTURE (gesture));
  catching = anything_moving (self);

  for (int a = 0; a < 2; a++) {
    Axis *ax = &self->axes[a];

    ebb_velocity_reset (&ax->velocity);
    ebb_velocity_add (&ax->velocity, time, 0);
    ax->held = 0;

    stop_fling (self, a);
    stop_anim (self, a);
    ax->base = content_value (self, a) + current_overdrag (self, a);
    /* What a correction by the child is measured against while the finger is down. */
    if (!(fabs (ax->want - gtk_adjustment_get_value (ax->adj)) <= self->preset.child_quantise_px))
      ax->want = gtk_adjustment_get_value (ax->adj);
  }

  if (catching) {
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    self->drag_state = DRAG_CLAIMED;
    press_cancel (self);
    press_strip (self, x, y);
    return;
  }

  self->drag_state = DRAG_PENDING;
  press_begin (self, x, y);
}

static void
drag_update_cb (GtkGestureDrag  *gesture,
                double           dx,
                double           dy,
                PrielScrollView *self)
{
  guint32 time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));
  double  pos[2] = { dx, dy };

  if (self->drag_state != DRAG_PENDING && self->drag_state != DRAG_CLAIMED)
    return;

  for (int a = 0; a < 2; a++) {
    ebb_velocity_add (&self->axes[a].velocity, time, pos[a] - self->last_pos[a]);
    self->last_pos[a] = pos[a];
  }
  note_event (self, time);

  if (self->drag_state == DRAG_PENDING) {
    int dominant = fabs (dy) >= fabs (dx) ? V : H;

    if (MAX (fabs (dx), fabs (dy)) < self->threshold)
      return;

    if (!self->axes[dominant].may) {
      self->drag_state = DRAG_IGNORED;
      gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
      return;
    }

    self->axes[dominant].offset = pos[dominant] < 0 ? -self->threshold : self->threshold;
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    self->drag_state = DRAG_CLAIMED;
    press_claim (self);
  }

  apply_drag (self, dx, dy);
}

static void
release_drag (PrielScrollView *self,
              double           now,
              gboolean         cancelled)
{
  double handed = 0;

  for (int a = 0; a < 2; a++) {
    Axis  *ax = &self->axes[a];
    double v = cancelled ? 0 : ebb_velocity_get (&ax->velocity, now);

    if (!ax->may)
      continue;

    if (ax->disp != 0) {
      settle_axis (self, a, v);
      continue;
    }

    if (cancelled || fabs (v) < self->preset.fling_min_velocity)
      continue;

    v = CLAMP (v, -self->preset.fling_max_velocity, self->preset.fling_max_velocity);
    if (fabs (v) > fabs (handed))
      handed = v;
    start_fling (self, a, v);
  }

  if (!cancelled) {
    double *copy = g_new (double, 1);

    *copy = handed;
    g_object_set_data_full (G_OBJECT (self), "priel-release-velocity", copy, g_free);
  }
}

static void
drag_end_cb (GtkGestureDrag  *gesture,
             double dx        G_GNUC_UNUSED,
             double dy        G_GNUC_UNUSED,
             PrielScrollView *self)
{
  DragState state = self->drag_state;
  guint32   time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));

  touch_hover_clear (self, GTK_GESTURE (gesture));
  self->drag_state = DRAG_IDLE;
  if (state == DRAG_PENDING) {
    press_release (self);
  } else if (state == DRAG_CLAIMED) {
    note_event (self, time);
    release_drag (self, time, FALSE);
  }
}

static void
drag_cancel_cb (GtkGesture *gesture        G_GNUC_UNUSED,
                GdkEventSequence *sequence G_GNUC_UNUSED,
                PrielScrollView           *self)
{
  DragState state = self->drag_state;

  touch_hover_clear (self, gesture);
  self->drag_state = DRAG_IDLE;
  if (state == DRAG_PENDING) {
    press_cancel (self);
  } else if (state == DRAG_CLAIMED) {
    release_drag (self, self->last_event_ms, TRUE);
  }
}

static void
drag_state_changed_cb (GtkGesture *gesture        G_GNUC_UNUSED,
                       GdkEventSequence *sequence G_GNUC_UNUSED,
                       GtkEventSequenceState      state,
                       PrielScrollView           *self)
{
  if (state == GTK_EVENT_SEQUENCE_DENIED) {
    if (self->drag_state == DRAG_PENDING)
      self->drag_state = DRAG_IGNORED;
    press_deny (self);
  }
}

static void
long_press_pressed_cb (GtkGestureLongPress *gesture,
                       double x             G_GNUC_UNUSED,
                       double y             G_GNUC_UNUSED,
                       PrielScrollView     *self)
{
  /* A long press without movement belongs to the child. A touch that caught moving content was the
   * view's from the start, and a finger that rests on it holds it. */
  if (self->drag_state != DRAG_CLAIMED)
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
}

static gboolean
scroll_cb (GtkEventControllerScroll *controller G_GNUC_UNUSED,
           double dx                            G_GNUC_UNUSED,
           double dy                            G_GNUC_UNUSED,
           PrielScrollView                     *self)
{
  /* Then the stock path runs alone: its glow and the displacement are never on screen together. */
  stop_all (self, TRUE);
  return GDK_EVENT_PROPAGATE;
}

/* A key that scrolls. GTK moves the content over the next frames, inside them, where the view takes
 * a write for the child's own and would go on with the fling. */
static gboolean
scroll_child_cb (GtkScrolledWindow *window G_GNUC_UNUSED,
                 GtkScrollType type        G_GNUC_UNUSED,
                 gboolean horizontal       G_GNUC_UNUSED,
                 PrielScrollView          *self)
{
  stop_all (self, TRUE);
  return FALSE;
}

static void
value_changed_cb (GtkAdjustment   *adj,
                  PrielScrollView *self)
{
  if (self->writing)
    return;

  /* A write that arrives while a frame is being produced belongs to the widgets producing it, so
   * it is the child's own layout arithmetic and not someone else scrolling: a GtkListView
   * re-derives the value from its anchor item in every allocation (gtk_adjustment_configure out of
   * gtk_widget_allocate) and lands a pixel or two off what the view wrote. Read as a foreign write
   * that cut a fling two frames after the release -- 78 px of 444 on the OnePlus 6T -- and crept
   * the drag's base away under the finger. Keyboard, focus, the scrollbar and an assistive tool
   * all reach the adjustment from a dispatched event or action, which GDK delivers between frames,
   * never inside one (docs/plan/v2/p72-scroll-stutter.md). */
  if (self->in_frame) {
    double value = gtk_adjustment_get_value (adj);

    /* What the child rounds away (child_quantise_px and less) stays ignored, as above. More than
     * that is not rounding: a list view that re-anchors on a row whose height it had only
     * estimated moves the value for a reason, and that position is the child's to own
     * (docs/design/scroll-view.md, "What the child rounds away"). Mid-fling the next tick would
     * write the stale origin's curve and erase the correction on the screen -- whole lists a
     * screen off where the finger had let go, +522 px in one frame on the OnePlus 6T
     * (docs/plan/v3/p98-list-jump.md) -- so a flinging axis takes the correction with it: the
     * origin moves by what the child moved the value, the coast stops that much short, and the
     * fling keeps running, unlike the same write outside a frame, which stops it
     * (docs/design/scroll-view.md, "Someone else writes the adjustment"). */
    for (int a = 0; a < 2; a++) {
      Axis *ax = &self->axes[a];

      if (ax->adj != adj || !(fabs (value - ax->want) > self->preset.child_quantise_px))
        continue;

      /* A finger that holds the content holds it at the corrected position too: its next movement
       * would otherwise write the position from before the correction. */
      if (ax->flinging)
        ax->origin += value - ax->want;
      else if (ax->may && (self->drag_state == DRAG_PENDING || self->drag_state == DRAG_CLAIMED))
        ax->base += value - ax->want;
      else
        continue;
      ax->want = value;
    }
    return;
  }

  for (int a = 0; a < 2; a++) {
    Axis *ax = &self->axes[a];

    if (ax->adj != adj)
      continue;

    stop_fling (self, a);
    /* Someone else's value is the position now, so nothing is carried for the child any more. */
    ax->want = gtk_adjustment_get_value (adj);
    if (self->drag_state == DRAG_CLAIMED && ax->may)
      ax->base = gtk_adjustment_get_value (adj) + current_overdrag (self, a) + direction (self, a) * ax->travel;
  }
}

static void
edge_reached_cb (GtkScrolledWindow *window G_GNUC_UNUSED,
                 GtkPositionType           pos,
                 PrielScrollView          *self)
{
  g_signal_emit (self, signals[SIGNAL_EDGE_REACHED], 0, pos);
}

static void
css_classes_cb (PrielScrollView *self)
{
  static const char *const classes[] = {
    "undershoot-top",
    "undershoot-bottom",
    "undershoot-start",
    "undershoot-end",
  };

  for (guint i = 0; i < G_N_ELEMENTS (classes); i++) {
    gboolean has = gtk_widget_has_css_class (GTK_WIDGET (self), classes[i]);

    if (has == gtk_widget_has_css_class (self->window, classes[i]))
      continue;
    if (has)
      gtk_widget_add_css_class (self->window, classes[i]);
    else
      gtk_widget_remove_css_class (self->window, classes[i]);
  }
}

/* ---- widget ---- */

static void
measure (GtkWidget     *widget,
         GtkOrientation orientation,
         int            for_size,
         int           *minimum,
         int           *natural,
         int           *minimum_baseline,
         int           *natural_baseline)
{
  gtk_widget_measure (PRIEL_SCROLL_VIEW (widget)->window, orientation, for_size, minimum, natural,
                      minimum_baseline, natural_baseline);
}

static GtkSizeRequestMode
get_request_mode (GtkWidget *widget)
{
  return gtk_widget_get_request_mode (PRIEL_SCROLL_VIEW (widget)->window);
}

static void
place_window (PrielScrollView *self,
              int              width,
              int              height,
              int              baseline,
              double           dx,
              double           dy)
{
  GskTransform *transform = NULL;

  if (dx != 0 || dy != 0)
    transform = gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT ((float) dx, (float) dy));
  gtk_widget_allocate (self->window, width, height, baseline, transform);
}

/* Where the focused widget sits on the content's own axis, for a widget inside the child. */
static gboolean
focus_span (PrielScrollView *self,
            double          *top,
            double          *bottom)
{
  GtkRoot        *root = gtk_widget_get_root (GTK_WIDGET (self));
  GtkWidget      *focus = root ? gtk_root_get_focus (root) : NULL;
  GtkWidget      *frame;
  graphene_rect_t bounds;

  if (focus == NULL || self->child == NULL)
    return FALSE;
  /* As the viewport does (gtkviewport.c, focus_change_handler): a GtkText stands for its entry. */
  if (GTK_IS_TEXT (focus))
    focus = gtk_widget_get_parent (focus);
  /* The child itself being focused says nothing about where in it the user is. */
  if (focus == NULL || !gtk_widget_is_ancestor (focus, self->child))
    return FALSE;

  /* The frame the child's content moves in: the viewport the scrolled window wraps a child that is
   * not scrollable in, else the scrollable child itself. */
  frame = gtk_widget_get_parent (self->child);
  if (frame == NULL || !GTK_IS_VIEWPORT (frame))
    frame = self->child;
  if (!gtk_widget_compute_bounds (focus, frame, &bounds))
    return FALSE;

  *top = bounds.origin.y + gtk_adjustment_get_value (self->axes[V].adj);
  *bottom = *top + bounds.size.height;
  return TRUE;
}

/* What a window of a new height does to the position, once the child has laid itself out for it
 * (docs/design/scroll-view.md, "Resize"). The window gets shorter and taller again for the
 * on-screen keyboard (a `fit` shell): a view that was at its end stays at its end, and a shrink never leaves
 * the focused widget outside the viewport.
 *
 * "At the end" tolerates what the child rounds away (child_quantise_px): a GtkListView lands a
 * pixel off the end it was sent to. Nothing is done while a drag, a fling or an edge spring owns
 * the position. No animation: the keyboard has moved the window already, and the position follows
 * the same frame. */
typedef struct
{
  gboolean at_end;
  gboolean focus_seen;
  double   page;
} ResizeBefore;

static void
resize_before (PrielScrollView *self,
               ResizeBefore    *before)
{
  GtkAdjustment *adj = self->axes[V].adj;
  double         page = gtk_adjustment_get_page_size (adj);
  double         upper = gtk_adjustment_get_upper (adj);
  double         top, bottom;

  before->page = page;
  before->at_end = self->child != NULL && page > 0 && upper > page &&
                   motion_of (self, V) == PRIEL_SCROLL_MOTION_NONE &&
                   gtk_adjustment_get_value (adj) >= upper - page - self->preset.child_quantise_px;

  /* Only a focused widget the user could see is kept in sight: a view scrolled away from the
   * focus, a list whose first row holds it, is not pulled back to it. */
  before->focus_seen = FALSE;
  if (page > 0 && focus_span (self, &top, &bottom)) {
    double value = gtk_adjustment_get_value (adj);

    before->focus_seen = bottom > value && top < value + page;
  }
}

/* Returns whether the value moved. */
static gboolean
resize_keep (PrielScrollView    *self,
             const ResizeBefore *before)
{
  Axis  *ax = &self->axes[V];
  double page = gtk_adjustment_get_page_size (ax->adj);
  double lower = gtk_adjustment_get_lower (ax->adj);
  double high = value_high (ax);
  double value = gtk_adjustment_get_value (ax->adj);
  double target = value, top, bottom;

  if (page == before->page || page <= 0 || motion_of (self, V) != PRIEL_SCROLL_MOTION_NONE)
    return FALSE;

  if (before->at_end)
    target = high;

  /* The focus goes into view by the least scroll and no margin: gtk_scroll_info_compute_for_
   * orientation (gtkscrollinfo.c) with the default scroll info is what GtkViewport's scroll_to
   * runs on a focus change; it takes the top edge when the widget is taller than the viewport. */
  if (page < before->page && before->focus_seen && focus_span (self, &top, &bottom)) {
    if (top < target)
      target = top;
    else if (bottom > target + page)
      target = bottom - page;
  }

  target = CLAMP (target, lower, high);
  if (fabs (target - value) < 1e-6)
    return FALSE;

  self->writing = TRUE;
  gtk_adjustment_set_value (ax->adj, target);
  ax->want = gtk_adjustment_get_value (ax->adj);
  self->writing = FALSE;
  return TRUE;
}

static void
size_allocate (GtkWidget *widget,
               int        width,
               int        height,
               int        baseline)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (widget);
  double           scale = device_scale (self);
  double           dx, dy, cx, cy;
  ResizeBefore     before;

  resize_before (self, &before);

  /* A held overdrag is stored as the overdrag, so it follows a size the test seam did not know yet. */
  for (int a = 0; a < 2; a++) {
    Axis *ax = &self->axes[a];

    if (ax->held != 0)
      ax->disp = -direction (self, a) * (ax->held < 0 ? -1 : 1) * band (self, a, fabs (ax->held));
  }

  dx = on_device_grid (self->axes[H].disp, scale);
  dy = on_device_grid (self->axes[V].disp, scale);
  place_window (self, width, height, baseline, dx, dy);

  /* A moved value is laid out once more, in this frame: the child places its content by it. */
  if (resize_keep (self, &before))
    place_window (self, width, height, baseline, dx, dy);

  /* Only now has the child been laid out, and only now is it known what its own arithmetic made of
   * the value the view wrote. What it dropped goes into the translation, so the content sits where
   * the curve put it. Placing the window again changes nothing but the transform, which does not
   * lay the subtree out a second time (gtkwidget.c:4352), and the child keeps the value it chose. */
  cx = on_device_grid (dx + content_remainder (self, H), scale);
  cy = on_device_grid (dy + content_remainder (self, V), scale);
  self->axes[H].carry = cx - dx;
  self->axes[V].carry = cy - dy;
  if (cx != dx || cy != dy)
    place_window (self, width, height, baseline, cx, cy);
}

/* The frame, from its first phase to its last. GDK pauses event delivery for all of it and runs the
 * whole cycle inside one main loop callback, so nothing but the frame's own update, layout and
 * paint can write an adjustment in between -- which is what tells the child's correction of the
 * value apart from a scroll made from outside, see value_changed_cb. Both phases are emitted on
 * every frame without being asked for; the measured order is before-paint, update, the child's
 * write, layout, paint, after-paint. */
static void
frame_entered_cb (GdkFrameClock *clock G_GNUC_UNUSED,
                  PrielScrollView     *self)
{
  self->in_frame = TRUE;
  if (self->hover_stale) {
    self->hover_stale = FALSE;
    if (self->touch_pointer && self->child)
      unhover (self, self->child);
  }
}

static void
frame_left_cb (GdkFrameClock *clock G_GNUC_UNUSED,
               PrielScrollView     *self)
{
  self->in_frame = FALSE;
}

static void
realize (GtkWidget *widget)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (widget);
  GdkFrameClock   *clock;

  GTK_WIDGET_CLASS (priel_scroll_view_parent_class)->realize (widget);

  clock = gtk_widget_get_frame_clock (widget);
  if (clock == NULL)
    return;
  g_signal_connect (clock, "before-paint", G_CALLBACK (frame_entered_cb), self);
  g_signal_connect (clock, "after-paint", G_CALLBACK (frame_left_cb), self);
}

static void
unrealize (GtkWidget *widget)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (widget);
  GdkFrameClock   *clock = gtk_widget_get_frame_clock (widget);

  if (clock != NULL) {
    g_signal_handlers_disconnect_by_func (clock, frame_entered_cb, self);
    g_signal_handlers_disconnect_by_func (clock, frame_left_cb, self);
  }
  self->in_frame = FALSE;

  GTK_WIDGET_CLASS (priel_scroll_view_parent_class)->unrealize (widget);
}

static void
unmap (GtkWidget *widget)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (widget);

  stop_all (self, TRUE);
  press_forget (self);
  self->drag_state = DRAG_IDLE;

  GTK_WIDGET_CLASS (priel_scroll_view_parent_class)->unmap (widget);
}

static void
priel_scroll_view_init (PrielScrollView *self)
{
  GtkEventController *motion;

  priel_adwaita_scroll_preset (&self->preset);
  g_weak_ref_init (&self->press_widget, NULL);

  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);
  priel_stylesheet_add (gtk_widget_get_display (GTK_WIDGET (self)), "scroll-view");

  self->window = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_kinetic_scrolling (GTK_SCROLLED_WINDOW (self->window), FALSE);
  gtk_widget_set_parent (self->window, GTK_WIDGET (self));
  g_signal_connect (self->window, "edge-reached", G_CALLBACK (edge_reached_cb), self);
  g_signal_connect (self->window, "scroll-child", G_CALLBACK (scroll_child_cb), self);

  self->axes[H].adj = gtk_scrolled_window_get_hadjustment (GTK_SCROLLED_WINDOW (self->window));
  self->axes[V].adj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->window));
  for (int a = 0; a < 2; a++) {
    /* Nothing is carried until the view has written once: before that the value is whatever the
     * child and the app made of it, and all of it is theirs. */
    self->axes[a].want = NAN;
    ebb_velocity_init (&self->axes[a].velocity, self->preset.velocity_estimator,
                       self->preset.velocity_window_ms, self->preset.velocity_idle_gap_ms);
    self->axes[a].velocity.from_release = self->preset.velocity_from_release;
    g_signal_connect (self->axes[a].adj, "value-changed", G_CALLBACK (value_changed_cb), self);
  }

  g_signal_connect_swapped (self, "notify::css-classes", G_CALLBACK (css_classes_cb), self);

  self->drag = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->drag), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->drag), GTK_PHASE_CAPTURE);
  g_signal_connect (self->drag, "drag-begin", G_CALLBACK (drag_begin_cb), self);
  g_signal_connect (self->drag, "drag-update", G_CALLBACK (drag_update_cb), self);
  g_signal_connect (self->drag, "drag-end", G_CALLBACK (drag_end_cb), self);
  g_signal_connect (self->drag, "cancel", G_CALLBACK (drag_cancel_cb), self);
  g_signal_connect (self->drag, "sequence-state-changed", G_CALLBACK (drag_state_changed_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->drag));

  self->long_press = gtk_gesture_long_press_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->long_press), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->long_press), GTK_PHASE_CAPTURE);
  g_signal_connect (self->long_press, "pressed", G_CALLBACK (long_press_pressed_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->long_press));
  gtk_gesture_group (self->long_press, self->drag);

  self->scroll = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  gtk_event_controller_set_propagation_phase (self->scroll, GTK_PHASE_CAPTURE);
  g_signal_connect (self->scroll, "scroll", G_CALLBACK (scroll_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->scroll);

  motion = gtk_event_controller_motion_new ();
  gtk_event_controller_set_propagation_phase (motion, GTK_PHASE_CAPTURE);
  g_signal_connect (motion, "motion", G_CALLBACK (pointer_motion_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), motion);
}

static void
dispose (GObject *object)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (object);

  g_clear_handle_id (&self->press_delay_id, g_source_remove);
  g_clear_handle_id (&self->press_flash_id, g_source_remove);
  if (self->tick_id) {
    gtk_widget_remove_tick_callback (GTK_WIDGET (self), self->tick_id);
    self->tick_id = 0;
  }
  for (int a = 0; a < 2; a++) {
    stop_anim (self, a);
    if (self->axes[a].adj)
      g_signal_handlers_disconnect_by_data (self->axes[a].adj, self);
  }
  g_clear_pointer (&self->window, gtk_widget_unparent);

  G_OBJECT_CLASS (priel_scroll_view_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  g_weak_ref_clear (&PRIEL_SCROLL_VIEW (object)->press_widget);

  G_OBJECT_CLASS (priel_scroll_view_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (object);

  switch (prop_id) {
  case PROP_CHILD:
    g_value_set_object (value, self->child);
    break;
  case PROP_HADJUSTMENT:
    g_value_set_object (value, self->axes[H].adj);
    break;
  case PROP_VADJUSTMENT:
    g_value_set_object (value, self->axes[V].adj);
    break;
  case PROP_HSCROLLBAR_POLICY:
    g_value_set_enum (value, priel_scroll_view_get_hscrollbar_policy (self));
    break;
  case PROP_VSCROLLBAR_POLICY:
    g_value_set_enum (value, priel_scroll_view_get_vscrollbar_policy (self));
    break;
  case PROP_PROPAGATE_NATURAL_WIDTH:
    g_value_set_boolean (value, priel_scroll_view_get_propagate_natural_width (self));
    break;
  case PROP_PROPAGATE_NATURAL_HEIGHT:
    g_value_set_boolean (value, priel_scroll_view_get_propagate_natural_height (self));
    break;
  case PROP_OVERLAY_SCROLLING:
    g_value_set_boolean (value, priel_scroll_view_get_overlay_scrolling (self));
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    g_value_set_boolean (value, self->allow_mouse_drag);
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
set_property (GObject      *object,
              guint         prop_id,
              const GValue *value,
              GParamSpec   *pspec)
{
  PrielScrollView *self = PRIEL_SCROLL_VIEW (object);

  switch (prop_id) {
  case PROP_CHILD:
    priel_scroll_view_set_child (self, g_value_get_object (value));
    break;
  case PROP_HSCROLLBAR_POLICY:
    priel_scroll_view_set_hscrollbar_policy (self, g_value_get_enum (value));
    break;
  case PROP_VSCROLLBAR_POLICY:
    priel_scroll_view_set_vscrollbar_policy (self, g_value_get_enum (value));
    break;
  case PROP_PROPAGATE_NATURAL_WIDTH:
    priel_scroll_view_set_propagate_natural_width (self, g_value_get_boolean (value));
    break;
  case PROP_PROPAGATE_NATURAL_HEIGHT:
    priel_scroll_view_set_propagate_natural_height (self, g_value_get_boolean (value));
    break;
  case PROP_OVERLAY_SCROLLING:
    priel_scroll_view_set_overlay_scrolling (self, g_value_get_boolean (value));
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    priel_scroll_view_set_allow_mouse_drag (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_scroll_view_class_init (PrielScrollViewClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  widget_class->measure = measure;
  widget_class->get_request_mode = get_request_mode;
  widget_class->size_allocate = size_allocate;
  widget_class->realize = realize;
  widget_class->unrealize = unrealize;
  widget_class->unmap = unmap;
  widget_class->state_flags_changed = state_flags_changed;

  /**
   * PrielScrollView:child:
   *
   * The content.
   *
   * A `GtkScrollable` is used as it is. Anything else is put into a `GtkViewport` by the inner
   * window. The getter returns the widget that was set, never the viewport.
   */
  props[PROP_CHILD] = g_param_spec_object ("child", NULL, NULL, GTK_TYPE_WIDGET,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:hadjustment:
   *
   * The horizontal adjustment, for reading and for scrolling by program.
   */
  props[PROP_HADJUSTMENT] = g_param_spec_object ("hadjustment", NULL, NULL, GTK_TYPE_ADJUSTMENT,
                                                 G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:vadjustment:
   *
   * The vertical adjustment, for reading and for scrolling by program.
   */
  props[PROP_VADJUSTMENT] = g_param_spec_object ("vadjustment", NULL, NULL, GTK_TYPE_ADJUSTMENT,
                                                 G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:hscrollbar-policy:
   *
   * When the horizontal scrollbar is shown.
   *
   * `GTK_POLICY_NEVER` also means no touch scrolling on that axis.
   */
  props[PROP_HSCROLLBAR_POLICY] = g_param_spec_enum ("hscrollbar-policy", NULL, NULL, GTK_TYPE_POLICY_TYPE, GTK_POLICY_AUTOMATIC,
                                                     G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:vscrollbar-policy:
   *
   * When the vertical scrollbar is shown.
   *
   * `GTK_POLICY_NEVER` also means no touch scrolling on that axis.
   */
  props[PROP_VSCROLLBAR_POLICY] = g_param_spec_enum ("vscrollbar-policy", NULL, NULL, GTK_TYPE_POLICY_TYPE, GTK_POLICY_AUTOMATIC,
                                                     G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:propagate-natural-width:
   *
   * Whether the view takes the natural width of its child.
   */
  props[PROP_PROPAGATE_NATURAL_WIDTH] = g_param_spec_boolean ("propagate-natural-width", NULL, NULL, FALSE,
                                                              G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:propagate-natural-height:
   *
   * Whether the view takes the natural height of its child.
   */
  props[PROP_PROPAGATE_NATURAL_HEIGHT] = g_param_spec_boolean ("propagate-natural-height", NULL, NULL, FALSE,
                                                               G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:overlay-scrolling:
   *
   * Whether the scrollbars are overlay scrollbars, as in `GtkScrolledWindow`.
   */
  props[PROP_OVERLAY_SCROLLING] = g_param_spec_boolean ("overlay-scrolling", NULL, NULL, TRUE,
                                                        G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielScrollView:allow-mouse-drag:
   *
   * Whether a drag with the primary mouse button scrolls.
   *
   * Mirrors `AdwSwipeTracker:allow-mouse-drag`. `FALSE` leaves a mouse to the child. A touch
   * scrolls either way. A change applies from the next press.
   */
  props[PROP_ALLOW_MOUSE_DRAG] = g_param_spec_boolean ("allow-mouse-drag", NULL, NULL, FALSE,
                                                       G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  /**
   * PrielScrollView::edge-reached:
   * @self: the view
   * @pos: the edge
   *
   * Emitted when the content has been scrolled to an edge.
   *
   * Re-emitted from the inner `GtkScrolledWindow`, so it follows the text direction as the stock
   * signal does.
   */
  signals[SIGNAL_EDGE_REACHED] = g_signal_new ("edge-reached", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                               NULL, NULL, g_cclosure_marshal_VOID__ENUM, G_TYPE_NONE, 1,
                                               GTK_TYPE_POSITION_TYPE);
  g_signal_set_va_marshaller (signals[SIGNAL_EDGE_REACHED], G_TYPE_FROM_CLASS (klass),
                              g_cclosure_marshal_VOID__ENUMv);

  /**
   * PrielScrollView::edge-overshot:
   * @self: the view
   * @pos: the edge
   *
   * Emitted when the content begins to give way past an edge.
   *
   * Emitted once each time the displacement leaves 0, by a drag or by a fling that reached the
   * end.
   */
  signals[SIGNAL_EDGE_OVERSHOT] = g_signal_new ("edge-overshot", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                                NULL, NULL, g_cclosure_marshal_VOID__ENUM, G_TYPE_NONE, 1,
                                                GTK_TYPE_POSITION_TYPE);
  g_signal_set_va_marshaller (signals[SIGNAL_EDGE_OVERSHOT], G_TYPE_FROM_CLASS (klass),
                              g_cclosure_marshal_VOID__ENUMv);

  gtk_widget_class_set_css_name (widget_class, "scroll-view");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GENERIC);
}

static void
add_child (GtkBuildable *buildable,
           GtkBuilder   *builder,
           GObject      *child,
           const char   *type)
{
  if (GTK_IS_WIDGET (child) && !type)
    priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (buildable), GTK_WIDGET (child));
  else
    parent_buildable_iface->add_child (buildable, builder, child, type);
}

static void
priel_scroll_view_buildable_init (GtkBuildableIface *iface)
{
  parent_buildable_iface = g_type_interface_peek_parent (iface);
  iface->add_child = add_child;
}

/* ---- public API ---- */

/**
 * priel_scroll_view_new:
 *
 * Creates a new `PrielScrollView`.
 *
 * Returns: (transfer floating): the new view
 */
GtkWidget *
priel_scroll_view_new (void)
{
  return g_object_new (PRIEL_TYPE_SCROLL_VIEW, NULL);
}

/**
 * priel_scroll_view_get_child:
 * @self: a view
 *
 * Gets the content.
 *
 * Returns: (transfer none) (nullable): the content
 */
GtkWidget *
priel_scroll_view_get_child (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), NULL);

  return self->child;
}

/**
 * priel_scroll_view_set_child:
 * @self: a view
 * @child: (nullable): the content
 *
 * Sets the content.
 */
void
priel_scroll_view_set_child (PrielScrollView *self,
                             GtkWidget       *child)
{
  g_return_if_fail (PRIEL_IS_SCROLL_VIEW (self));
  g_return_if_fail (child == NULL || GTK_IS_WIDGET (child));

  if (self->child == child)
    return;

  /* The motion was the old content's. */
  stop_all (self, TRUE);
  for (int a = 0; a < 2; a++)
    self->axes[a].want = NAN;

  self->child = child;
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (self->window), child);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CHILD]);
}

/**
 * priel_scroll_view_get_hadjustment:
 * @self: a view
 *
 * Gets the horizontal adjustment.
 *
 * Returns: (transfer none): the adjustment
 */
GtkAdjustment *
priel_scroll_view_get_hadjustment (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), NULL);

  return self->axes[H].adj;
}

/**
 * priel_scroll_view_get_vadjustment:
 * @self: a view
 *
 * Gets the vertical adjustment.
 *
 * Returns: (transfer none): the adjustment
 */
GtkAdjustment *
priel_scroll_view_get_vadjustment (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), NULL);

  return self->axes[V].adj;
}

/**
 * priel_scroll_view_get_hscrollbar_policy:
 * @self: a view
 *
 * Gets when the horizontal scrollbar is shown.
 *
 * Returns: the policy
 */
GtkPolicyType
priel_scroll_view_get_hscrollbar_policy (PrielScrollView *self)
{
  GtkPolicyType policy;

  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), GTK_POLICY_AUTOMATIC);

  gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (self->window), &policy, NULL);
  return policy;
}

/**
 * priel_scroll_view_set_hscrollbar_policy:
 * @self: a view
 * @policy: the policy
 *
 * Sets when the horizontal scrollbar is shown.
 */
void
priel_scroll_view_set_hscrollbar_policy (PrielScrollView *self,
                                         GtkPolicyType    policy)
{
  GtkPolicyType v;

  g_return_if_fail (PRIEL_IS_SCROLL_VIEW (self));

  if (priel_scroll_view_get_hscrollbar_policy (self) == policy)
    return;
  gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (self->window), NULL, &v);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (self->window), policy, v);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_HSCROLLBAR_POLICY]);
}

/**
 * priel_scroll_view_get_vscrollbar_policy:
 * @self: a view
 *
 * Gets when the vertical scrollbar is shown.
 *
 * Returns: the policy
 */
GtkPolicyType
priel_scroll_view_get_vscrollbar_policy (PrielScrollView *self)
{
  GtkPolicyType policy;

  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), GTK_POLICY_AUTOMATIC);

  gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (self->window), NULL, &policy);
  return policy;
}

/**
 * priel_scroll_view_set_vscrollbar_policy:
 * @self: a view
 * @policy: the policy
 *
 * Sets when the vertical scrollbar is shown.
 */
void
priel_scroll_view_set_vscrollbar_policy (PrielScrollView *self,
                                         GtkPolicyType    policy)
{
  GtkPolicyType h;

  g_return_if_fail (PRIEL_IS_SCROLL_VIEW (self));

  if (priel_scroll_view_get_vscrollbar_policy (self) == policy)
    return;
  gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (self->window), &h, NULL);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (self->window), h, policy);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_VSCROLLBAR_POLICY]);
}

/**
 * priel_scroll_view_get_propagate_natural_width:
 * @self: a view
 *
 * Gets whether the view takes the natural width of its child.
 *
 * Returns: whether it does
 */
gboolean
priel_scroll_view_get_propagate_natural_width (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), FALSE);

  return gtk_scrolled_window_get_propagate_natural_width (GTK_SCROLLED_WINDOW (self->window));
}

/**
 * priel_scroll_view_set_propagate_natural_width:
 * @self: a view
 * @propagate: whether the view takes the natural width of its child
 *
 * Sets whether the view takes the natural width of its child.
 */
void
priel_scroll_view_set_propagate_natural_width (PrielScrollView *self,
                                               gboolean         propagate)
{
  g_return_if_fail (PRIEL_IS_SCROLL_VIEW (self));

  propagate = !!propagate;
  if (priel_scroll_view_get_propagate_natural_width (self) == propagate)
    return;
  gtk_scrolled_window_set_propagate_natural_width (GTK_SCROLLED_WINDOW (self->window), propagate);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_PROPAGATE_NATURAL_WIDTH]);
}

/**
 * priel_scroll_view_get_propagate_natural_height:
 * @self: a view
 *
 * Gets whether the view takes the natural height of its child.
 *
 * Returns: whether it does
 */
gboolean
priel_scroll_view_get_propagate_natural_height (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), FALSE);

  return gtk_scrolled_window_get_propagate_natural_height (GTK_SCROLLED_WINDOW (self->window));
}

/**
 * priel_scroll_view_set_propagate_natural_height:
 * @self: a view
 * @propagate: whether the view takes the natural height of its child
 *
 * Sets whether the view takes the natural height of its child.
 */
void
priel_scroll_view_set_propagate_natural_height (PrielScrollView *self,
                                                gboolean         propagate)
{
  g_return_if_fail (PRIEL_IS_SCROLL_VIEW (self));

  propagate = !!propagate;
  if (priel_scroll_view_get_propagate_natural_height (self) == propagate)
    return;
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (self->window), propagate);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_PROPAGATE_NATURAL_HEIGHT]);
}

/**
 * priel_scroll_view_get_overlay_scrolling:
 * @self: a view
 *
 * Gets whether the scrollbars are overlay scrollbars.
 *
 * Returns: whether they are
 */
gboolean
priel_scroll_view_get_overlay_scrolling (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), TRUE);

  return gtk_scrolled_window_get_overlay_scrolling (GTK_SCROLLED_WINDOW (self->window));
}

/**
 * priel_scroll_view_set_overlay_scrolling:
 * @self: a view
 * @overlay_scrolling: whether the scrollbars are overlay scrollbars
 *
 * Sets whether the scrollbars are overlay scrollbars.
 */
void
priel_scroll_view_set_overlay_scrolling (PrielScrollView *self,
                                         gboolean         overlay_scrolling)
{
  g_return_if_fail (PRIEL_IS_SCROLL_VIEW (self));

  overlay_scrolling = !!overlay_scrolling;
  if (priel_scroll_view_get_overlay_scrolling (self) == overlay_scrolling)
    return;
  gtk_scrolled_window_set_overlay_scrolling (GTK_SCROLLED_WINDOW (self->window), overlay_scrolling);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_OVERLAY_SCROLLING]);
}

/**
 * priel_scroll_view_get_allow_mouse_drag:
 * @self: a view
 *
 * Gets whether a drag with the primary mouse button scrolls.
 *
 * Returns: whether a mouse drag scrolls
 */
gboolean
priel_scroll_view_get_allow_mouse_drag (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), FALSE);

  return self->allow_mouse_drag;
}

/**
 * priel_scroll_view_set_allow_mouse_drag:
 * @self: a view
 * @allow_mouse_drag: whether a mouse drag scrolls
 *
 * Sets whether a drag with the primary mouse button scrolls.
 */
void
priel_scroll_view_set_allow_mouse_drag (PrielScrollView *self,
                                        gboolean         allow_mouse_drag)
{
  g_return_if_fail (PRIEL_IS_SCROLL_VIEW (self));

  allow_mouse_drag = !!allow_mouse_drag;
  if (self->allow_mouse_drag == allow_mouse_drag)
    return;

  self->allow_mouse_drag = allow_mouse_drag;
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->drag), !allow_mouse_drag);
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->long_press), !allow_mouse_drag);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ALLOW_MOUSE_DRAG]);
}

/* ---- seam ---- */

void
priel_scroll_view_hold_overdrag (PrielScrollView *self,
                                 GtkOrientation   orientation,
                                 double           overdrag)
{
  Axis *ax = &self->axes[orientation];

  stop_fling (self, orientation);
  stop_anim (self, orientation);
  ax->held = overdrag;
  if (overdrag != 0)
    write_value (self, orientation, overdrag < 0 ? value_low (ax) : value_high (ax));
  set_overdrag (self, orientation, overdrag);
}

void
priel_scroll_view_release_overdrag (PrielScrollView *self,
                                    GtkOrientation   orientation,
                                    double           velocity)
{
  settle_axis (self, orientation, velocity);
}

void
priel_scroll_view_start_fling (PrielScrollView *self,
                               GtkOrientation   orientation,
                               double           velocity)
{
  if (axis_may_scroll (self, orientation))
    start_fling (self, orientation, velocity);
}

void
priel_scroll_view_leave_drag (PrielScrollView *self)
{
  if (self->drag_state == DRAG_PENDING)
    gtk_gesture_set_state (self->drag, GTK_EVENT_SEQUENCE_DENIED);
}

void
priel_scroll_view_stop (PrielScrollView *self)
{
  stop_all (self, TRUE);
}

void
priel_scroll_view_scroll_to (PrielScrollView *self,
                             GtkOrientation   orientation,
                             double           value)
{
  Axis               *ax = &self->axes[orientation];
  AdwAnimationTarget *target;
  gpointer           *data;
  double              from;

  stop_all (self, TRUE);
  value = CLAMP (value, value_low (ax), value_high (ax));
  from = gtk_adjustment_get_value (ax->adj);

  if (from == value)
    return;
  if (!animations_enabled (self) || reduced_motion (self) || !gtk_widget_get_mapped (GTK_WIDGET (self))) {
    write_value (self, orientation, value);
    return;
  }

  data = g_new (gpointer, 2);
  data[0] = self;
  data[1] = GINT_TO_POINTER (orientation);
  target = adw_callback_animation_target_new (scroll_to_value_cb, data, g_free);
  /* The navigation spring: a scroll to a position is a move between two places, as a page push is. */
  ax->anim = adw_spring_animation_new (GTK_WIDGET (self), from, value, adw_spring_params_new (1, 1, 1000), target);
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (ax->anim), TRUE);
  ax->anim_kind = PRIEL_SCROLL_MOTION_SCROLL_TO;
  g_signal_connect (ax->anim, "done", G_CALLBACK (scroll_to_done_cb), data);
  adw_animation_play (ax->anim);
}

double
priel_scroll_view_get_displacement (PrielScrollView *self,
                                    GtkOrientation   orientation)
{
  return self->axes[orientation].disp;
}

double
priel_scroll_view_get_content_carry (PrielScrollView *self,
                                     GtkOrientation   orientation)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), 0);

  return self->axes[orientation].carry;
}

PrielScrollMotion
priel_scroll_view_get_motion (PrielScrollView *self,
                              GtkOrientation   orientation)
{
  return motion_of (self, orientation);
}

double
priel_scroll_view_get_fling_velocity (PrielScrollView *self,
                                      GtkOrientation   orientation)
{
  Axis *ax = &self->axes[orientation];

  if (!ax->flinging)
    return 0;
  return ebb_fling_velocity_at (&ax->fling, ax->elapsed);
}

guint
priel_scroll_view_get_hover_visits (PrielScrollView *self)
{
  g_return_val_if_fail (PRIEL_IS_SCROLL_VIEW (self), 0);

  return self->hover_visits;
}

gboolean
priel_scroll_view_get_press_held (PrielScrollView *self)
{
  return self->press_active;
}

GtkWidget *
priel_scroll_view_get_window (PrielScrollView *self)
{
  return self->window;
}
