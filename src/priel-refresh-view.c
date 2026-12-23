/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-refresh-view-private.h"

#include <adwaita.h>
#include <math.h>

#include "ebb-haptics.h"
#include "ebb-overscroll.h"
#include "ebb-rubber-band.h"
#include "ebb-velocity.h"
#include "priel-adwaita-preset.h"
#include "priel-announce-private.h"
#include "priel-stylesheet-private.h"

#define _(s) g_dgettext ("priel", s)

/**
 * PrielRefreshView:
 *
 * A view that refreshes its content when it is pulled down.
 *
 * Use `PrielRefreshView` only where the content comes from somewhere else, such as a mail server,
 * a feed or a device, and where "check now" means something to the person. Content that keeps
 * itself up to date does not need it, and a pull that visibly does nothing teaches people to
 * distrust the gesture everywhere.
 *
 * The pull is a shortcut for touchscreens and never the only way to refresh. Give the app an
 * action that does the same, bind it to <kbd>Ctrl</kbd>+<kbd>R</kbd> and <kbd>F5</kbd>, and show
 * it as a button or a menu item. `PrielRefreshView` installs no shortcut and no action of its own.
 *
 * Set [property@Priel.RefreshView:refreshing] to `TRUE` when that action runs, so that the
 * refresh shows whichever way it started, and to `FALSE` when the content has arrived
 * or the attempt has failed. Tell the person what came of it: `PrielRefreshView` announces only
 * the start.
 *
 * Only one `PrielRefreshView` should sit above any one list. Do not nest them.
 *
 * # CSS nodes
 *
 * ```
 * refresh-view[.armed]
 * ├── stack.indicator
 * │   ├── widget.cue
 * │   │   └── image
 * │   └── image.spinner
 * ├── <child>
 * └── revealer.floating
 *     └── widget.osd
 *         └── image.spinner
 * ```
 *
 * # Accessibility
 *
 * `PrielRefreshView` uses the `GTK_ACCESSIBLE_ROLE_GROUP` role. The child is busy while the view
 * is refreshing.
 */

typedef enum {
  DRAG_IDLE,
  DRAG_PENDING,
  DRAG_CLAIMED,
  DRAG_IGNORED,
} DragState;

struct _PrielRefreshView
{
  GtkWidget parent_instance;

  GtkWidget *child;
  GtkWidget *indicator;
  GtkWidget *cue;
  GtkWidget *spinner;
  GtkWidget *revealer;
  GtkWidget *osd;

  GtkGesture         *drag;
  GtkEventController *scroll;
  EbbOverscroll       overscroll;
  guint               overscroll_timeout;
  EbbPreset           preset;
  EbbHaptics         *haptics;
  EbbVelocity         velocity;

  AdwAnimation *anim;

  double gap;
  double pull;
  double pull_ref;
  double last_dy;
  double threshold;

  DragState        drag_state;
  PrielRefreshForm form;
  gboolean         refreshing;
  gboolean         enabled;
  gboolean         allow_mouse_drag;
  gboolean         pulling;
  gboolean         armed;
  gboolean         armed_fired;
  gboolean         opening;
  gboolean         undecided;
  gboolean         pending_float;
  gboolean         pointer_pull;
  gboolean         quiet;

  char                             *announcement;
  GtkAccessibleAnnouncementPriority announcement_priority;
  guint                             announcement_count;
  guint                             haptic_count[EBB_HAPTIC_N_EVENTS];
};

enum {
  PROP_0,
  PROP_CHILD,
  PROP_REFRESHING,
  PROP_ENABLED,
  PROP_ALLOW_MOUSE_DRAG,
  N_PROPS
};

enum {
  SIGNAL_REFRESH_REQUESTED,
  N_SIGNALS
};

static GParamSpec *props[N_PROPS];
static guint       signals[N_SIGNALS];

static GtkBuildableIface *parent_buildable_iface;

static void priel_refresh_view_buildable_init (GtkBuildableIface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielRefreshView, priel_refresh_view, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_BUILDABLE, priel_refresh_view_buildable_init))

static void     animate_to (PrielRefreshView *self, double target, double velocity, gboolean driven);
static gboolean pointer_device (GtkGesture *gesture);

/* ---- geometry ---- */

/* The band of docs/design/end-of-content.md: one curve at every end, against the view's height. */
static double
band_extent (PrielRefreshView *self)
{
  return gtk_widget_get_height (GTK_WIDGET (self));
}

static double
slope (PrielRefreshView *self,
       double            pull)
{
  double c = self->preset.rubber_band_c;
  double d = band_extent (self);

  if (d <= 0)
    return 1;
  return c * d * d / ((d + c * pull) * (d + c * pull));
}

/* The finger travel whose gap is `gap`: what a touch that catches a settle continues from. */
static double
travel_inverse (PrielRefreshView *self,
                double            gap)
{
  double d = band_extent (self);

  if (d <= 0 || gap <= 0 || gap >= d)
    return 0;
  return ebb_rubber_band_inverse (gap, 1 / d) / self->preset.rubber_band_c;
}

double
priel_refresh_view_travel (PrielRefreshView *self,
                           double            pull)
{
  double d = band_extent (self);

  if (d <= 0 || pull <= 0)
    return 0;
  return ebb_rubber_band (self->preset.rubber_band_c * pull, 1 / d);
}

static double
hold_height (PrielRefreshView *self)
{
  int natural = 0;

  gtk_widget_measure (self->indicator, GTK_ORIENTATION_VERTICAL, -1, NULL, &natural, NULL, NULL);
  return natural;
}

static int
gap_px (PrielRefreshView *self)
{
  return (int) round (self->gap);
}

/* ---- helpers ---- */

static gboolean
reduced_motion (PrielRefreshView *self)
{
  int value = 0;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-interface-reduced-motion", &value, NULL);
  return value == GTK_REDUCED_MOTION_REDUCE;
}

static void
fire_haptic (PrielRefreshView *self,
             EbbHapticEvent    event)
{
  /* A pointer has no haptic (P63): nothing fires, so nothing counts. */
  if (self->quiet)
    return;

  self->haptic_count[event]++;

  if (!self->haptics) {
    GApplication *app = g_application_get_default ();
    const char   *id = app ? g_application_get_application_id (app) : NULL;

    self->haptics = ebb_haptics_new (id ? id : "eu.jumplink.Priel", priel_adwaita_haptic_names (), NULL);
  }
  ebb_haptics_fire (self->haptics, event);
}

static void
announce (PrielRefreshView *self)
{
  g_free (self->announcement);
  self->announcement = g_strdup (_ ("Refreshing"));
  self->announcement_priority = GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM;
  self->announcement_count++;
  priel_announce (GTK_ACCESSIBLE (self), self->announcement, self->announcement_priority);
}

static gboolean
at_top (PrielRefreshView *self,
        double            x,
        double            y)
{
  GtkWidget *w = gtk_widget_pick (GTK_WIDGET (self), x, y, GTK_PICK_DEFAULT);

  /* A GtkScrollable covers the scrollers that are not a GtkScrolledWindow (PrielScrollView,
   * libspongy's view, an app's own): each scrolls its child through the child's adjustment. */
  for (; w && w != GTK_WIDGET (self); w = gtk_widget_get_parent (w)) {
    GtkAdjustment *adj = NULL;

    if (GTK_IS_SCROLLED_WINDOW (w))
      adj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (w));
    else if (GTK_IS_SCROLLABLE (w))
      adj = gtk_scrollable_get_vadjustment (GTK_SCROLLABLE (w));
    if (adj && gtk_adjustment_get_value (adj) > gtk_adjustment_get_lower (adj))
      return FALSE;
  }
  return TRUE;
}

static gboolean
content_at_top (PrielRefreshView *self)
{
  /* Below the gap: while it is open, the indicator is what sits at the top of the view. */
  return at_top (self, gtk_widget_get_width (GTK_WIDGET (self)) / 2.0, gap_px (self) + hold_height (self) / 2.0);
}

static void
update_indicator (PrielRefreshView *self)
{
  gboolean show = gap_px (self) > 0 || self->form == PRIEL_REFRESH_FORM_GAP;

  gtk_widget_set_child_visible (self->indicator, show);
  if (!show)
    gtk_stack_set_visible_child_name (GTK_STACK (self->indicator), "cue");
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
set_gap (PrielRefreshView *self,
         double            value)
{
  self->gap = value;
  update_indicator (self);
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

static void
set_armed (PrielRefreshView *self,
           gboolean          armed)
{
  if (self->armed == armed)
    return;

  self->armed = armed;
  if (armed)
    gtk_widget_add_css_class (GTK_WIDGET (self), "armed");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (self), "armed");
}

static void
update_busy (PrielRefreshView *self)
{
  if (self->child)
    gtk_accessible_update_state (GTK_ACCESSIBLE (self->child), GTK_ACCESSIBLE_STATE_BUSY, self->refreshing, -1);
}

static void
reveal (PrielRefreshView *self,
        gboolean          show,
        gboolean          jump)
{
  guint duration = gtk_revealer_get_transition_duration (GTK_REVEALER (self->revealer));

  if (jump)
    gtk_revealer_set_transition_duration (GTK_REVEALER (self->revealer), 0);
  gtk_revealer_set_reveal_child (GTK_REVEALER (self->revealer), show);
  if (jump)
    gtk_revealer_set_transition_duration (GTK_REVEALER (self->revealer), duration);
}

static void
check_floating_gone (PrielRefreshView *self)
{
  if (self->form == PRIEL_REFRESH_FORM_FLOATING && !self->refreshing &&
      !gtk_revealer_get_reveal_child (GTK_REVEALER (self->revealer)) &&
      !gtk_revealer_get_child_revealed (GTK_REVEALER (self->revealer)))
    self->form = PRIEL_REFRESH_FORM_NONE;
}

static void
child_revealed_cb (PrielRefreshView *self)
{
  check_floating_gone (self);
}

/* ---- animation ---- */

static void
settled (PrielRefreshView *self)
{
  gboolean was_opening = self->opening;

  self->opening = FALSE;
  if (self->pulling)
    return;

  if (self->refreshing) {
    if (self->pending_float) {
      self->pending_float = FALSE;
      self->form = PRIEL_REFRESH_FORM_FLOATING;
      reveal (self, TRUE, !gtk_widget_get_mapped (GTK_WIDGET (self)));
      update_indicator (self);
    }
    return;
  }

  if (self->form == PRIEL_REFRESH_FORM_GAP) {
    if (self->gap > 0.5 && was_opening) {
      animate_to (self, 0, 0, FALSE);
    } else if (self->gap <= 0.5) {
      self->form = PRIEL_REFRESH_FORM_NONE;
      update_indicator (self);
    }
  }
}

static void
value_cb (double   value,
          gpointer user_data)
{
  set_gap (user_data, value);
}

static void
done_cb (AdwAnimation *animation G_GNUC_UNUSED,
         PrielRefreshView       *self)
{
  settled (self);
}

static void
stop_animation (PrielRefreshView *self)
{
  if (self->anim) {
    adw_animation_pause (self->anim);
    g_clear_object (&self->anim);
  }
}

static void
animate_to (PrielRefreshView *self,
            double            target,
            double            velocity,
            gboolean          driven)
{
  stop_animation (self);

  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || (!driven && reduced_motion (self)) ||
      fabs (self->gap - target) < 0.01) {
    set_gap (self, target);
    settled (self);
    return;
  }

  self->anim = adw_spring_animation_new (GTK_WIDGET (self), self->gap, target,
                                         adw_spring_params_new (1, 1, 1000),
                                         adw_callback_animation_target_new (value_cb, self, NULL));
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (self->anim), TRUE);
  adw_spring_animation_set_initial_velocity (ADW_SPRING_ANIMATION (self->anim), velocity);
  g_signal_connect (self->anim, "done", G_CALLBACK (done_cb), self);
  adw_animation_play (self->anim);
}

static double
running_velocity (PrielRefreshView *self)
{
  if (self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING)
    return adw_spring_animation_get_velocity (ADW_SPRING_ANIMATION (self->anim));
  return 0;
}

/* ---- the pull ---- */

static void
update_pull (PrielRefreshView *self,
             double            pull)
{
  self->pull = MAX (0, pull);
  set_gap (self, priel_refresh_view_travel (self, self->pull));
  gtk_widget_set_opacity (self->cue, MIN (1, self->pull / self->preset.band_arm_px));

  set_armed (self, self->pull >= self->preset.band_arm_px);
  if (self->armed && !self->armed_fired) {
    self->armed_fired = TRUE;
    fire_haptic (self, EBB_HAPTIC_ARMED);
  }
}

static void
begin_pull (PrielRefreshView *self,
            double            pull)
{
  stop_animation (self);
  self->opening = FALSE;
  self->pulling = TRUE;
  self->armed_fired = FALSE;
  self->form = PRIEL_REFRESH_FORM_NONE;
  gtk_stack_set_visible_child_name (GTK_STACK (self->indicator), "cue");
  update_pull (self, pull);
}

static void
set_refreshing_state (PrielRefreshView *self,
                      gboolean          refreshing)
{
  self->refreshing = refreshing;
  update_busy (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_REFRESHING]);
}

static void
open_gap (PrielRefreshView *self,
          double            velocity)
{
  self->form = PRIEL_REFRESH_FORM_GAP;
  self->opening = TRUE;
  gtk_stack_set_visible_child_name (GTK_STACK (self->indicator), "spinner");
  update_indicator (self);
  animate_to (self, hold_height (self), velocity, FALSE);
}

static void
end_pull (PrielRefreshView *self,
          double            velocity)
{
  gboolean fire = self->pull >= self->preset.band_arm_px;
  double  *handed = g_new (double, 1);

  /* What the measurement reads back (demo/priel-probe.c): the velocity this release hands to the
   * spring. Plain object data, so nothing about it is exported. */
  *handed = velocity;
  g_object_set_data_full (G_OBJECT (self), "priel-release-velocity", handed, g_free);

  self->pulling = FALSE;
  set_armed (self, FALSE);

  if (!fire) {
    animate_to (self, 0, velocity, TRUE);
    return;
  }

  set_refreshing_state (self, TRUE);
  self->form = PRIEL_REFRESH_FORM_GAP;
  self->opening = TRUE;
  gtk_stack_set_visible_child_name (GTK_STACK (self->indicator), "spinner");
  animate_to (self, hold_height (self), velocity, TRUE);
  fire_haptic (self, EBB_HAPTIC_COMMIT);
  announce (self);
  g_signal_emit (self, signals[SIGNAL_REFRESH_REQUESTED], 0);
}

static void
cancel_pull (PrielRefreshView *self)
{
  if (!self->pulling)
    return;

  self->pulling = FALSE;
  set_armed (self, FALSE);
  animate_to (self, 0, 0, TRUE);
}

void
priel_refresh_view_hold_pull (PrielRefreshView *self,
                              double            pull)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));

  if (!self->pulling) {
    self->drag_state = DRAG_CLAIMED;
    begin_pull (self, pull);
  } else {
    update_pull (self, pull);
  }
}

void
priel_refresh_view_release_pull (PrielRefreshView *self,
                                 double            velocity)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));

  if (!self->pulling)
    return;
  self->drag_state = DRAG_IDLE;
  end_pull (self, velocity);
}

void
priel_refresh_view_cancel_pull (PrielRefreshView *self)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));

  self->drag_state = DRAG_IDLE;
  cancel_pull (self);
}

/* ---- app-set refreshing ---- */

static void
decide_form (PrielRefreshView *self,
             gboolean          jump)
{
  if (self->form == PRIEL_REFRESH_FORM_FLOATING) {
    reveal (self, TRUE, jump);
    return;
  }

  if (content_at_top (self)) {
    if (jump) {
      self->form = PRIEL_REFRESH_FORM_GAP;
      gtk_stack_set_visible_child_name (GTK_STACK (self->indicator), "spinner");
      stop_animation (self);
      set_gap (self, hold_height (self));
    } else {
      open_gap (self, running_velocity (self));
    }
  } else if (self->opening) {
    /* The gap is on its way and shows this refresh too. */
  } else if (self->gap > 0.5 && self->form == PRIEL_REFRESH_FORM_GAP) {
    self->pending_float = TRUE;
  } else {
    self->form = PRIEL_REFRESH_FORM_FLOATING;
    reveal (self, TRUE, jump);
  }
}

static void
start_by_app (PrielRefreshView *self)
{
  if (self->drag_state == DRAG_CLAIMED && self->pulling) {
    /* A touch goes on and is ignored until it lifts. A wheel or two fingers have no touch. */
    self->drag_state = self->pointer_pull ? DRAG_IDLE : DRAG_IGNORED;
    self->pulling = FALSE;
    set_armed (self, FALSE);
    open_gap (self, 0);
    return;
  }

  if (!gtk_widget_get_mapped (GTK_WIDGET (self))) {
    self->undecided = TRUE;
    return;
  }

  decide_form (self, FALSE);
}

static void
stop_by_app (PrielRefreshView *self)
{
  self->pending_float = FALSE;
  self->undecided = FALSE;

  if (self->form == PRIEL_REFRESH_FORM_FLOATING) {
    reveal (self, FALSE, !gtk_widget_get_mapped (GTK_WIDGET (self)));
    check_floating_gone (self);
  } else if (self->form == PRIEL_REFRESH_FORM_GAP && !self->opening) {
    animate_to (self, 0, 0, FALSE);
  }
}

/* ---- gesture ---- */

/* A refresh is shown, or on its way in or out. */
static gboolean
is_busy (PrielRefreshView *self)
{
  return self->refreshing || self->opening || self->form == PRIEL_REFRESH_FORM_FLOATING ||
         gtk_revealer_get_child_revealed (GTK_REVEALER (self->revealer));
}

static void
drag_begin_cb (GtkGestureDrag   *gesture,
               double            x,
               double            y,
               PrielRefreshView *self)
{
  self->drag_state = DRAG_IDLE;

  /* Not `enabled`: that counts at the threshold. */
  if (is_busy (self) || !at_top (self, x, y)) {
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
    return;
  }

  {
    int threshold = 0;

    g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-dnd-drag-threshold", &threshold, NULL);
    self->threshold = threshold;
  }
  self->drag_state = DRAG_PENDING;
  ebb_velocity_reset (&self->velocity);
}

static void
drag_update_cb (GtkGestureDrag   *gesture,
                double            dx,
                double            dy,
                PrielRefreshView *self)
{
  guint32 time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));

  if (self->drag_state == DRAG_PENDING) {
    double initial = 0;

    if (hypot (dx, dy) < self->threshold)
      return;

    if (!self->enabled || is_busy (self) || !(dy > 0 && dy >= fabs (dx))) {
      self->drag_state = DRAG_IGNORED;
      gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
      return;
    }

    /* A second touch during a settle continues from the pull whose travel is the current gap. */
    if (self->gap > 0)
      initial = travel_inverse (self, self->gap);

    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    self->quiet = pointer_device (GTK_GESTURE (gesture));
    self->drag_state = DRAG_CLAIMED;
    self->pull_ref = dy - initial;
    self->last_dy = dy;
    begin_pull (self, initial);
    return;
  }

  if (self->drag_state != DRAG_CLAIMED || !self->pulling)
    return;

  ebb_velocity_add (&self->velocity, time, dy - self->last_dy);
  self->last_dy = dy;

  {
    double pull = dy - self->pull_ref;

    if (pull < 0) {
      self->pull_ref = dy;
      pull = 0;
    }
    update_pull (self, pull);
  }
}

static void
drag_end_cb (GtkGestureDrag   *gesture,
             double dx         G_GNUC_UNUSED,
             double dy         G_GNUC_UNUSED,
             PrielRefreshView *self)
{
  DragState state = self->drag_state;

  self->drag_state = DRAG_IDLE;
  if (state == DRAG_CLAIMED && self->pulling) {
    guint32 time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));

    end_pull (self, ebb_velocity_get (&self->velocity, time) * slope (self, self->pull));
  }
}

static void
drag_cancel_cb (GtkGesture *gesture        G_GNUC_UNUSED,
                GdkEventSequence *sequence G_GNUC_UNUSED,
                PrielRefreshView          *self)
{
  DragState state = self->drag_state;

  self->drag_state = DRAG_IDLE;
  if (state == DRAG_CLAIMED)
    cancel_pull (self);
}

/* ---- the pointer path (P63, docs/design/touch-arbitration.md point 6) ---- */

/* The press was not a touch: a mouse drag under allow-mouse-drag. It fires no haptic. */
static gboolean
pointer_device (GtkGesture *gesture)
{
  GdkDevice *device = gtk_gesture_get_device (gesture);

  return device && gdk_device_get_source (device) != GDK_SOURCE_TOUCHSCREEN;
}

static gboolean
event_point (PrielRefreshView   *self,
             GtkEventController *controller,
             double             *x,
             double             *y)
{
  GdkEvent        *event = gtk_event_controller_get_current_event (controller);
  GtkNative       *native = gtk_widget_get_native (GTK_WIDGET (self));
  double           ex, ey, sx, sy;
  graphene_point_t in, out;

  if (!event || !native || !gdk_event_get_position (event, &ex, &ey))
    return FALSE;
  gtk_native_get_surface_transform (native, &sx, &sy);
  in = GRAPHENE_POINT_INIT (ex - sx, ey - sy);
  if (!gtk_widget_compute_point (GTK_WIDGET (native), GTK_WIDGET (self), &in, &out))
    return FALSE;
  *x = out.x;
  *y = out.y;
  return TRUE;
}

/* The page size of the scrolled window under the pointer, which sets GTK's wheel step. */
static double
page_size_at (PrielRefreshView *self,
              double            x,
              double            y)
{
  GtkWidget *w = gtk_widget_pick (GTK_WIDGET (self), x, y, GTK_PICK_DEFAULT);

  for (; w && w != GTK_WIDGET (self); w = gtk_widget_get_parent (w)) {
    if (GTK_IS_SCROLLED_WINDOW (w))
      return gtk_adjustment_get_page_size (gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (w)));
  }
  return gtk_widget_get_height (GTK_WIDGET (self));
}

/* The same eligibility as drag-begin, without a touch in progress. */
static gboolean
pointer_eligible (PrielRefreshView *self)
{
  return self->enabled && !is_busy (self) && (self->drag_state == DRAG_IDLE || self->pointer_pull);
}

static void
overscroll_finish (PrielRefreshView *self,
                   gboolean          cancel)
{
  g_clear_handle_id (&self->overscroll_timeout, g_source_remove);
  if (ebb_overscroll_is_open (&self->overscroll))
    ebb_overscroll_end (&self->overscroll);
  if (!self->pointer_pull)
    return;
  self->pointer_pull = FALSE;
  if (cancel)
    priel_refresh_view_cancel_pull (self);
  else
    priel_refresh_view_release_pull (self, 0);
}

static void
overscroll_pause_cb (gpointer data)
{
  PrielRefreshView *self = data;

  self->overscroll_timeout = 0;
  overscroll_finish (self, FALSE);
}

static gboolean
overscroll_cb (GtkEventControllerScroll *controller,
               double dx                 G_GNUC_UNUSED,
               double                    dy,
               PrielRefreshView         *self)
{
  GtkEventController *c = GTK_EVENT_CONTROLLER (controller);
  gboolean            wheel = gtk_event_controller_scroll_get_unit (controller) == GDK_SCROLL_UNIT_WHEEL;
  double              x = gtk_widget_get_width (GTK_WIDGET (self)) / 2.0, y = 0;
  double              time = gtk_event_controller_get_current_event_time (c);
  double              px;
  gboolean            can_arm, taken;

  if (dy == 0)
    return GDK_EVENT_PROPAGATE;

  /* An app-set refresh or a touch took the view over mid-run: this run is not ours any more. */
  if (self->pointer_pull && !self->pulling) {
    overscroll_finish (self, FALSE);
    return GDK_EVENT_PROPAGATE;
  }

  if (!event_point (self, c, &x, &y))
    y = gap_px (self) + 1;
  can_arm = pointer_eligible (self) && at_top (self, x, y);

  /* What the list would have moved: GTK's step per wheel notch, and its factor for smooth deltas
   * (gtkscrolledwindow.c get_wheel_detent_scroll_step, MAGIC_SCROLL_FACTOR). */
  px = -dy * (wheel ? ebb_overscroll_wheel_step (page_size_at (self, x, y)) : 2.5);

  taken = ebb_overscroll_feed (&self->overscroll, wheel ? EBB_OVERSCROLL_WHEEL : EBB_OVERSCROLL_SMOOTH, px, time,
                               can_arm);
  if (wheel && ebb_overscroll_is_open (&self->overscroll)) {
    g_clear_handle_id (&self->overscroll_timeout, g_source_remove);
    self->overscroll_timeout = g_timeout_add_once (self->preset.scroll_pause_ms, overscroll_pause_cb, self);
  }
  if (!taken)
    return GDK_EVENT_PROPAGATE;

  self->quiet = TRUE;
  self->pointer_pull = TRUE;
  priel_refresh_view_hold_pull (self, ebb_overscroll_get_pull (&self->overscroll));
  return GDK_EVENT_STOP;
}

static void
overscroll_begin_cb (GtkEventControllerScroll *controller,
                     PrielRefreshView         *self)
{
  GtkEventController *c = GTK_EVENT_CONTROLLER (controller);
  double              x = gtk_widget_get_width (GTK_WIDGET (self)) / 2.0, y = 0;

  overscroll_finish (self, FALSE);
  if (!event_point (self, c, &x, &y))
    y = gap_px (self) + 1;
  ebb_overscroll_begin (&self->overscroll, pointer_eligible (self) && at_top (self, x, y));
}

static void
overscroll_end_cb (GtkEventControllerScroll *controller G_GNUC_UNUSED,
                   PrielRefreshView                    *self)
{
  overscroll_finish (self, FALSE);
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
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (widget);

  *minimum = *natural = 0;
  *minimum_baseline = *natural_baseline = -1;

  if (self->child && gtk_widget_should_layout (self->child))
    gtk_widget_measure (self->child, orientation, for_size, minimum, natural, NULL, NULL);
}

static void
size_allocate (GtkWidget   *widget,
               int          width,
               int          height,
               int baseline G_GNUC_UNUSED)
{
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (widget);
  int               gap;
  int               nat_w, nat_h;

  /* D is read each frame (docs/design/end-of-content.md): a held pull follows the view's height. */
  if (self->pulling) {
    int before = gap_px (self);

    self->gap = priel_refresh_view_travel (self, self->pull);
    if (gap_px (self) != before)
      update_indicator (self);
  }
  gap = gap_px (self);

  gtk_widget_measure (self->indicator, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &nat_w, NULL, NULL);
  gtk_widget_measure (self->indicator, GTK_ORIENTATION_VERTICAL, nat_w, NULL, &nat_h, NULL, NULL);
  gtk_widget_size_allocate (self->indicator, &(GtkAllocation){ (width - nat_w) / 2, 0, nat_w, nat_h }, -1);

  if (self->child && gtk_widget_should_layout (self->child)) {
    int min_h = 0;

    gtk_widget_measure (self->child, GTK_ORIENTATION_VERTICAL, width, &min_h, NULL, NULL, NULL);
    gtk_widget_size_allocate (self->child, &(GtkAllocation){ 0, gap, width, MAX (height - gap, min_h) }, -1);
  }

  gtk_widget_measure (self->revealer, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &nat_w, NULL, NULL);
  gtk_widget_measure (self->revealer, GTK_ORIENTATION_VERTICAL, nat_w, NULL, &nat_h, NULL, NULL);
  gtk_widget_size_allocate (self->revealer, &(GtkAllocation){ (width - nat_w) / 2, 0, nat_w, nat_h }, -1);

  /* A refresh that began before the first map is decided once the child has its place: the pick
   * that finds out whether the content is scrolled needs an allocation. */
  if (self->undecided && gtk_widget_get_mapped (widget)) {
    self->undecided = FALSE;
    if (self->refreshing) {
      decide_form (self, TRUE);
      gap = gap_px (self);
      if (self->child && gtk_widget_should_layout (self->child)) {
        int min_h = 0;

        gtk_widget_measure (self->child, GTK_ORIENTATION_VERTICAL, width, &min_h, NULL, NULL, NULL);
        gtk_widget_size_allocate (self->child, &(GtkAllocation){ 0, gap, width, MAX (height - gap, min_h) }, -1);
      }
    }
  }
}

static void
snapshot (GtkWidget   *widget,
          GtkSnapshot *snapshot)
{
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (widget);

  if (gtk_widget_get_child_visible (self->indicator)) {
    gtk_snapshot_push_clip (snapshot, &GRAPHENE_RECT_INIT (0, 0, gtk_widget_get_width (widget), gap_px (self)));
    gtk_widget_snapshot_child (widget, self->indicator, snapshot);
    gtk_snapshot_pop (snapshot);
  }
  if (self->child)
    gtk_widget_snapshot_child (widget, self->child, snapshot);
  gtk_widget_snapshot_child (widget, self->revealer, snapshot);
}

static void
map (GtkWidget *widget)
{
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (widget);

  GTK_WIDGET_CLASS (priel_refresh_view_parent_class)->map (widget);

  /* undecided is resolved by the first size_allocate after this. */
  if (self->undecided)
    gtk_widget_queue_allocate (widget);
}

static void
unmap (GtkWidget *widget)
{
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (widget);

  overscroll_finish (self, TRUE);
  if (self->pulling)
    cancel_pull (self);
  self->drag_state = DRAG_IDLE;

  GTK_WIDGET_CLASS (priel_refresh_view_parent_class)->unmap (widget);
}

/* ---- construction ---- */

static GtkWidget *
make_spinner (gboolean still)
{
  GtkWidget *spinner;

  if (still) {
    spinner = gtk_image_new_from_paintable (GDK_PAINTABLE (adw_spinner_paintable_new (NULL)));
    gtk_image_set_pixel_size (GTK_IMAGE (spinner), 24);
  } else {
    spinner = adw_spinner_new ();
  }
  gtk_widget_add_css_class (spinner, "spinner");
  gtk_accessible_update_property (GTK_ACCESSIBLE (spinner), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Refreshing"), -1);
  return spinner;
}

void
priel_refresh_view_set_still_spinner (PrielRefreshView *self,
                                      gboolean          still)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));

  gtk_stack_set_visible_child_name (GTK_STACK (self->indicator), "cue");
  gtk_stack_remove (GTK_STACK (self->indicator), self->spinner);
  self->spinner = make_spinner (still);
  gtk_stack_add_named (GTK_STACK (self->indicator), self->spinner, "spinner");

  adw_bin_set_child (ADW_BIN (self->osd), make_spinner (still));
}

static void
priel_refresh_view_init (PrielRefreshView *self)
{
  GtkWidget *image;

  priel_adwaita_preset (TRUE, &self->preset);
  ebb_velocity_init (&self->velocity, self->preset.estimator, self->preset.velocity_window_ms,
                     self->preset.velocity_idle_gap_ms);
  self->velocity.from_release = self->preset.velocity_from_release;
  self->enabled = TRUE;

  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);
  priel_stylesheet_add (gtk_widget_get_display (GTK_WIDGET (self)), "refresh-view");

  self->indicator = gtk_stack_new ();
  gtk_widget_add_css_class (self->indicator, "indicator");
  gtk_stack_set_hhomogeneous (GTK_STACK (self->indicator), TRUE);
  gtk_stack_set_vhomogeneous (GTK_STACK (self->indicator), TRUE);
  gtk_stack_set_transition_type (GTK_STACK (self->indicator), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
  gtk_widget_set_halign (self->indicator, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (self->indicator, GTK_ALIGN_START);
  gtk_widget_set_child_visible (self->indicator, FALSE);

  self->cue = adw_bin_new ();
  gtk_widget_add_css_class (self->cue, "cue");
  image = gtk_image_new_from_icon_name ("view-refresh-symbolic");
  gtk_image_set_pixel_size (GTK_IMAGE (image), 16);
  gtk_accessible_update_property (GTK_ACCESSIBLE (image), GTK_ACCESSIBLE_PROPERTY_LABEL, NULL, -1);
  adw_bin_set_child (ADW_BIN (self->cue), image);
  gtk_stack_add_named (GTK_STACK (self->indicator), self->cue, "cue");

  self->spinner = make_spinner (FALSE);
  gtk_stack_add_named (GTK_STACK (self->indicator), self->spinner, "spinner");
  gtk_widget_set_parent (self->indicator, GTK_WIDGET (self));

  self->revealer = gtk_revealer_new ();
  gtk_widget_add_css_class (self->revealer, "floating");
  gtk_revealer_set_transition_type (GTK_REVEALER (self->revealer), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
  gtk_widget_set_halign (self->revealer, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (self->revealer, GTK_ALIGN_START);
  gtk_widget_set_can_target (self->revealer, FALSE);
  self->osd = adw_bin_new ();
  gtk_widget_add_css_class (self->osd, "osd");
  adw_bin_set_child (ADW_BIN (self->osd), make_spinner (FALSE));
  gtk_revealer_set_child (GTK_REVEALER (self->revealer), self->osd);
  gtk_widget_set_parent (self->revealer, GTK_WIDGET (self));
  g_signal_connect_swapped (self->revealer, "notify::child-revealed", G_CALLBACK (child_revealed_cb), self);

  self->drag = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->drag), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->drag), GTK_PHASE_CAPTURE);
  g_signal_connect (self->drag, "drag-begin", G_CALLBACK (drag_begin_cb), self);
  g_signal_connect (self->drag, "drag-update", G_CALLBACK (drag_update_cb), self);
  g_signal_connect (self->drag, "drag-end", G_CALLBACK (drag_end_cb), self);
  g_signal_connect (self->drag, "cancel", G_CALLBACK (drag_cancel_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->drag));

  ebb_overscroll_init (&self->overscroll, self->preset.scroll_pause_ms);
  self->scroll = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
  gtk_event_controller_set_propagation_phase (self->scroll, GTK_PHASE_CAPTURE);
  g_signal_connect (self->scroll, "scroll-begin", G_CALLBACK (overscroll_begin_cb), self);
  g_signal_connect (self->scroll, "scroll", G_CALLBACK (overscroll_cb), self);
  g_signal_connect (self->scroll, "scroll-end", G_CALLBACK (overscroll_end_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->scroll);
}

static void
dispose (GObject *object)
{
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (object);

  g_clear_handle_id (&self->overscroll_timeout, g_source_remove);
  stop_animation (self);
  g_clear_pointer (&self->child, gtk_widget_unparent);
  g_clear_pointer (&self->indicator, gtk_widget_unparent);
  g_clear_pointer (&self->revealer, gtk_widget_unparent);

  G_OBJECT_CLASS (priel_refresh_view_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (object);

  g_clear_pointer (&self->haptics, ebb_haptics_free);
  g_clear_pointer (&self->announcement, g_free);

  G_OBJECT_CLASS (priel_refresh_view_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (object);

  switch (prop_id) {
  case PROP_CHILD:
    g_value_set_object (value, self->child);
    break;
  case PROP_REFRESHING:
    g_value_set_boolean (value, self->refreshing);
    break;
  case PROP_ENABLED:
    g_value_set_boolean (value, self->enabled);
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
  PrielRefreshView *self = PRIEL_REFRESH_VIEW (object);

  switch (prop_id) {
  case PROP_CHILD:
    priel_refresh_view_set_child (self, g_value_get_object (value));
    break;
  case PROP_REFRESHING:
    priel_refresh_view_set_refreshing (self, g_value_get_boolean (value));
    break;
  case PROP_ENABLED:
    priel_refresh_view_set_enabled (self, g_value_get_boolean (value));
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    priel_refresh_view_set_allow_mouse_drag (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_refresh_view_class_init (PrielRefreshViewClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  widget_class->measure = measure;
  widget_class->size_allocate = size_allocate;
  widget_class->snapshot = snapshot;
  widget_class->map = map;
  widget_class->unmap = unmap;

  /**
   * PrielRefreshView:child:
   *
   * The content, usually a `GtkScrolledWindow` or something that holds one.
   */
  props[PROP_CHILD] = g_param_spec_object ("child", NULL, NULL, GTK_TYPE_WIDGET,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielRefreshView:refreshing:
   *
   * `TRUE` while the app loads.
   *
   * The view sets it to `TRUE` itself at an armed release. Only the app sets it to `FALSE`.
   * Setting it to `TRUE` shows the indicator without a gesture, in the gap when the content is
   * at its top and floating over it otherwise, and emits no signal.
   */
  props[PROP_REFRESHING] = g_param_spec_boolean ("refreshing", NULL, NULL, FALSE,
                                                 G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielRefreshView:enabled:
   *
   * Whether a pull is claimed.
   *
   * `FALSE` leaves every touch to the child. [property@Priel.RefreshView:refreshing] works
   * either way.
   *
   * What counts is the value at the moment a touch has moved as far as a drag needs. If only the
   * child knows whether a drag is its own, and answers later, such as a web page in another
   * process, keep this `FALSE` and set it to `TRUE` when the answer comes. Without an answer in
   * time the child keeps the drag.
   */
  props[PROP_ENABLED] = g_param_spec_boolean ("enabled", NULL, NULL, TRUE,
                                              G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielRefreshView:allow-mouse-drag:
   *
   * Whether a drag with the primary mouse button pulls.
   *
   * Mirrors `AdwSwipeTracker:allow-mouse-drag`. `FALSE` leaves a mouse to the child. A touch pulls
   * either way. A change applies from the next press.
   */
  props[PROP_ALLOW_MOUSE_DRAG] = g_param_spec_boolean ("allow-mouse-drag", NULL, NULL, FALSE,
                                                       G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  /**
   * PrielRefreshView::refresh-requested:
   *
   * Emitted when a pull was released armed.
   *
   * [property@Priel.RefreshView:refreshing] is already `TRUE`. Emitted once per release and never
   * for a change the app made.
   */
  signals[SIGNAL_REFRESH_REQUESTED] = g_signal_new ("refresh-requested", G_TYPE_FROM_CLASS (klass),
                                                    G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);

  gtk_widget_class_set_css_name (widget_class, "refresh-view");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GROUP);
}

static void
add_child (GtkBuildable *buildable,
           GtkBuilder   *builder,
           GObject      *child,
           const char   *type)
{
  if (GTK_IS_WIDGET (child) && !type)
    priel_refresh_view_set_child (PRIEL_REFRESH_VIEW (buildable), GTK_WIDGET (child));
  else
    parent_buildable_iface->add_child (buildable, builder, child, type);
}

static void
priel_refresh_view_buildable_init (GtkBuildableIface *iface)
{
  parent_buildable_iface = g_type_interface_peek_parent (iface);
  iface->add_child = add_child;
}

/* ---- public API ---- */

/**
 * priel_refresh_view_new:
 *
 * Creates a new `PrielRefreshView`.
 *
 * Returns: (transfer floating): the new view
 */
GtkWidget *
priel_refresh_view_new (void)
{
  return g_object_new (PRIEL_TYPE_REFRESH_VIEW, NULL);
}

/**
 * priel_refresh_view_get_child:
 * @self: a view
 *
 * Gets the content.
 *
 * Returns: (transfer none) (nullable): the child
 */
GtkWidget *
priel_refresh_view_get_child (PrielRefreshView *self)
{
  g_return_val_if_fail (PRIEL_IS_REFRESH_VIEW (self), NULL);

  return self->child;
}

/**
 * priel_refresh_view_set_child:
 * @self: a view
 * @child: (nullable): the content
 *
 * Sets the content.
 */
void
priel_refresh_view_set_child (PrielRefreshView *self,
                              GtkWidget        *child)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));
  g_return_if_fail (child == NULL || GTK_IS_WIDGET (child));

  if (self->child == child)
    return;

  if (self->child) {
    gtk_accessible_reset_state (GTK_ACCESSIBLE (self->child), GTK_ACCESSIBLE_STATE_BUSY);
    gtk_widget_unparent (self->child);
  }
  self->child = child;
  if (child) {
    gtk_widget_insert_before (child, GTK_WIDGET (self), self->revealer);
    update_busy (self);
  }
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CHILD]);
}

/**
 * priel_refresh_view_get_refreshing:
 * @self: a view
 *
 * Gets whether the view is refreshing.
 *
 * Returns: whether the view is refreshing
 */
gboolean
priel_refresh_view_get_refreshing (PrielRefreshView *self)
{
  g_return_val_if_fail (PRIEL_IS_REFRESH_VIEW (self), FALSE);

  return self->refreshing;
}

/**
 * priel_refresh_view_set_refreshing:
 * @self: a view
 * @refreshing: whether the app is loading
 *
 * Sets whether the view is refreshing.
 */
void
priel_refresh_view_set_refreshing (PrielRefreshView *self,
                                   gboolean          refreshing)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));

  refreshing = !!refreshing;
  if (self->refreshing == refreshing)
    return;

  set_refreshing_state (self, refreshing);
  /* A notify handler took it back, and that call has done everything. */
  if (self->refreshing != refreshing)
    return;
  if (refreshing) {
    announce (self);
    start_by_app (self);
  } else {
    stop_by_app (self);
  }
}

/**
 * priel_refresh_view_get_enabled:
 * @self: a view
 *
 * Gets whether a pull is claimed.
 *
 * Returns: whether a pull is claimed
 */
gboolean
priel_refresh_view_get_enabled (PrielRefreshView *self)
{
  g_return_val_if_fail (PRIEL_IS_REFRESH_VIEW (self), FALSE);

  return self->enabled;
}

/**
 * priel_refresh_view_set_enabled:
 * @self: a view
 * @enabled: whether a pull is claimed
 *
 * Sets whether a pull is claimed.
 */
void
priel_refresh_view_set_enabled (PrielRefreshView *self,
                                gboolean          enabled)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));

  enabled = !!enabled;
  if (self->enabled == enabled)
    return;

  self->enabled = enabled;
  if (!enabled) {
    /* A touch before the threshold can still become a pull. */
    if (self->drag_state != DRAG_PENDING)
      self->drag_state = DRAG_IDLE;
    cancel_pull (self);
  }
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ENABLED]);
}

/**
 * priel_refresh_view_get_allow_mouse_drag:
 * @self: a view
 *
 * Gets whether a drag with the primary mouse button pulls.
 *
 * Returns: whether a mouse drag pulls
 */
gboolean
priel_refresh_view_get_allow_mouse_drag (PrielRefreshView *self)
{
  g_return_val_if_fail (PRIEL_IS_REFRESH_VIEW (self), FALSE);

  return self->allow_mouse_drag;
}

/**
 * priel_refresh_view_set_allow_mouse_drag:
 * @self: a view
 * @allow_mouse_drag: whether a mouse drag pulls
 *
 * Sets whether a drag with the primary mouse button pulls.
 */
void
priel_refresh_view_set_allow_mouse_drag (PrielRefreshView *self,
                                         gboolean          allow_mouse_drag)
{
  g_return_if_fail (PRIEL_IS_REFRESH_VIEW (self));

  allow_mouse_drag = !!allow_mouse_drag;
  if (self->allow_mouse_drag == allow_mouse_drag)
    return;

  self->allow_mouse_drag = allow_mouse_drag;
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->drag), !allow_mouse_drag);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ALLOW_MOUSE_DRAG]);
}

/* ---- seam ---- */

int
priel_refresh_view_get_gap (PrielRefreshView *self)
{
  return gap_px (self);
}

PrielRefreshForm
priel_refresh_view_get_form (PrielRefreshView *self)
{
  return self->form;
}

gboolean
priel_refresh_view_get_animating (PrielRefreshView *self)
{
  return self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING;
}

gboolean
priel_refresh_view_get_armed (PrielRefreshView *self)
{
  return self->armed;
}

gboolean
priel_refresh_view_get_pulling (PrielRefreshView *self)
{
  return self->pulling;
}

double
priel_refresh_view_get_cue_opacity (PrielRefreshView *self)
{
  return gtk_widget_get_opacity (self->cue);
}

const char *
priel_refresh_view_get_announcement (PrielRefreshView                  *self,
                                     GtkAccessibleAnnouncementPriority *priority)
{
  if (priority)
    *priority = self->announcement_priority;
  return self->announcement;
}

guint
priel_refresh_view_get_announcement_count (PrielRefreshView *self)
{
  return self->announcement_count;
}

guint
priel_refresh_view_get_haptic_count (PrielRefreshView *self,
                                     int               event)
{
  return self->haptic_count[event];
}

const char *
priel_refresh_view_get_indicator_page (PrielRefreshView *self)
{
  return gtk_stack_get_visible_child_name (GTK_STACK (self->indicator));
}

GtkWidget *
priel_refresh_view_get_indicator (PrielRefreshView *self)
{
  return self->indicator;
}

GtkWidget *
priel_refresh_view_get_floating (PrielRefreshView *self)
{
  return self->revealer;
}
