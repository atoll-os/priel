/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-time-column-private.h"

#include <adwaita.h>
#include <math.h>

#include "ebb-fling.h"
#include "ebb-rubber-band.h"
#include "ebb-velocity.h"
#include "priel-adwaita-preset.h"

/* docs/design/time-picker.md is the authority for everything here. */

/* U+2236 RATIO sits at the height of the digits; the colon sits on the baseline. */
#define SEPARATOR "∶"
#define PAGE 10

struct _PrielTimeColumn
{
  GtkWidget parent_instance;

  GtkWidget      *selection;
  GtkIMContext   *im;
  GtkGesture     *drag;
  AdwAnimation   *settle;
  EbbHaptics     *haptics;
  EbbVelocity     velocity;
  EbbScrollPreset preset;
  double          band_c;

  PrielTimeRange range;
  gboolean       separator;
  double         scale;
  int            value;
  /* What is drawn is value + offset, in rows. A roll counts its rows from where it began, and BASE is
   * the row of the value. */
  double offset;
  int    base;
  guint  roll; /* grows with every end of a roll */

  /* The input method is on. A focus alone does not switch it on, because a phone answers that with its
   * keyboard: a tap does, and what follows from it. */
  gboolean editing;

  int typed; /* the first digit of a number being typed, or -1 */
  int typed_over;

  /* The finger. */
  gboolean touch;
  gboolean pressed;
  gboolean caught;  /* the press stopped a roll, so it is no tap */
  gboolean moved;   /* past the drag threshold in any direction, so it is no tap either */
  gboolean rolling; /* the digits follow the finger */
  gboolean cancelled;
  double   last_y;
  double   origin_y;
  double   origin;

  /* The coast. */
  guint    tick;
  gint64   fling_start;
  EbbFling fling;
  double   fling_from;
  double   fling_to;
  double   fling_scale;

  guint haptic_count;
  guint refused_count;
};

enum {
  /* The person changed the value. */
  SIGNAL_CHANGED,
  /* The focus is to go on to the next column (1) or back (-1); handled when it could. */
  SIGNAL_MOVE,
  N_SIGNALS
};

static guint signals[N_SIGNALS];

static void accessible_range_init (GtkAccessibleRangeInterface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielTimeColumn, priel_time_column, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_ACCESSIBLE_RANGE, accessible_range_init))

/* ---- the rules ---- */

PrielTimeTyped
priel_time_type_digit (const PrielTimeRange *range,
                       int                   first,
                       int                   digit,
                       int                  *number)
{
  if (first < 0) {
    *number = digit;
    return digit * 10 > range->typed_max ? PRIEL_TIME_TYPED_DONE : PRIEL_TIME_TYPED_MORE;
  }
  if (first * 10 + digit > range->typed_max || first * 10 + digit < range->min)
    return PRIEL_TIME_TYPED_REFUSED;
  *number = first * 10 + digit;
  return PRIEL_TIME_TYPED_DONE;
}

int
priel_time_range_step (const PrielTimeRange *range,
                       int                   value,
                       int                   delta)
{
  int count = range->max - range->min + 1;

  if (!range->wrap)
    return CLAMP (value + delta, range->min, range->max);
  return range->min + ((value - range->min + delta) % count + count) % count;
}

/* ---- helpers ---- */

static gboolean
moves_at_once (PrielTimeColumn *self)
{
  gboolean animations = TRUE;
  int      reduced = 0;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-enable-animations", &animations,
                "gtk-interface-reduced-motion", &reduced, NULL);
  return !animations || reduced == GTK_REDUCED_MOTION_REDUCE;
}

static void
fire_haptic (PrielTimeColumn *self)
{
  /* A pointer has no haptic (P63): nothing fires, so nothing counts. */
  if (!self->touch)
    return;

  self->haptic_count++;
  if (!self->haptics) {
    GApplication *app = g_application_get_default ();
    const char   *id = app ? g_application_get_application_id (app) : NULL;

    self->haptics = ebb_haptics_new (id ? id : "eu.jumplink.Priel", priel_adwaita_haptic_names (), NULL);
  }
  ebb_haptics_fire (self->haptics, EBB_HAPTIC_SELECTION);
}

static PangoLayout *
make_layout (PrielTimeColumn *self,
             const char      *text)
{
  PangoLayout *layout = gtk_widget_create_pango_layout (GTK_WIDGET (self), text);
  g_autoptr (PangoAttrList) attributes = pango_attr_list_new ();

  /* A widget's Pango context carries the font of its style and not the font features, which GTK
   * applies in its own text widgets only. Without it a 1 is narrower and the digits jump. */
  pango_attr_list_insert (attributes, pango_attr_font_features_new ("tnum"));
  pango_layout_set_attributes (layout, attributes);
  return layout;
}

static PangoLayout *
make_number (PrielTimeColumn *self,
             int              number)
{
  g_autofree char *text = g_strdup_printf ("%02d", number);

  return make_layout (self, text);
}

/* The size of the digits and the separator at the full size. */
static void
measure_text (PrielTimeColumn *self,
              int             *digits,
              int             *separator,
              int             *height)
{
  g_autoptr (PangoLayout) number = make_number (self, 0);
  int w, h;

  pango_layout_get_pixel_size (number, &w, &h);
  *digits = w;
  *height = h;
  *separator = 0;
  if (self->separator) {
    g_autoptr (PangoLayout) colon = make_layout (self, SEPARATOR);

    pango_layout_get_pixel_size (colon, &w, NULL);
    *separator = w;
  }
}

/* The height of a number as it is drawn, so the digits stay under the finger when they are scaled. */
static double
row_height (PrielTimeColumn *self)
{
  int digits, separator, height;

  measure_text (self, &digits, &separator, &height);
  return MAX (1, height * self->scale);
}

static void
update_accessible (PrielTimeColumn *self)
{
  gtk_accessible_update_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, (double) self->range.min,
                                  GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, (double) self->range.max,
                                  GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, (double) self->value, -1);
}

/* Takes over VALUE as the person's. The handlers may set another one, or drop the column. */
static void
change_value (PrielTimeColumn *self,
              int              value)
{
  if (self->value == value)
    return;

  self->value = value;
  update_accessible (self);
  gtk_widget_queue_draw (GTK_WIDGET (self));
  g_signal_emit (self, signals[SIGNAL_CHANGED], 0);
}

static void
forget_typing (PrielTimeColumn *self)
{
  self->typed = -1;
}

/* ---- the roll ---- */

static void
stop_motion (PrielTimeColumn *self)
{
  if (self->tick) {
    gtk_widget_remove_tick_callback (GTK_WIDGET (self), self->tick);
    self->tick = 0;
  }
  if (adw_animation_get_state (self->settle) == ADW_ANIMATION_PLAYING)
    adw_animation_pause (self->settle);
}

static void
end_roll (PrielTimeColumn *self)
{
  stop_motion (self);
  self->roll++;
  self->rolling = FALSE;
  self->offset = 0;
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

/* The scroll view's band past an end of the range, both ways, in rows. What it shows stays under the
 * height of the view, which is one row. */
static double
band (PrielTimeColumn *self,
      double           over,
      gboolean         inverse)
{
  double c = self->band_c;
  double rows = fabs (over);

  return copysign (inverse ? ebb_rubber_band_inverse (MIN (rows, 0.99), 1) / c : ebb_rubber_band (c * rows, 1), over);
}

static gboolean
past_an_end (PrielTimeColumn *self,
             int              value)
{
  return !self->range.wrap && ((value == self->range.max && self->offset > 0) ||
                               (value == self->range.min && self->offset < 0));
}

/* Rolls to the row POSITION. The nearest number becomes the value. FALSE when a handler of the change
 * put another value in, which ended the roll. */
static gboolean
roll_to (PrielTimeColumn *self,
         double           position)
{
  int   row = (int) floor (position + 0.5);
  int   value = priel_time_range_step (&self->range, self->value, row - self->base);
  guint roll = self->roll;

  self->base = self->range.wrap ? row : self->base + value - self->value;
  self->offset = position - self->base;
  if (past_an_end (self, value))
    self->offset = band (self, self->offset, FALSE);
  gtk_widget_queue_draw (GTK_WIDGET (self));

  if (value != self->value) {
    fire_haptic (self);
    change_value (self, value);
  }
  return self->roll == roll;
}

static void
settle_cb (double           value,
           PrielTimeColumn *self)
{
  self->offset = value;
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

static void
settle_done_cb (AdwAnimation *animation G_GNUC_UNUSED,
                PrielTimeColumn        *self)
{
  self->rolling = FALSE;
  self->offset = 0;
}

static void
settle (PrielTimeColumn *self,
        double           velocity)
{
  if (self->offset == 0 || moves_at_once (self)) {
    end_roll (self);
    return;
  }
  adw_spring_animation_set_value_from (ADW_SPRING_ANIMATION (self->settle), self->offset);
  adw_spring_animation_set_initial_velocity (ADW_SPRING_ANIMATION (self->settle), velocity);
  adw_animation_play (self->settle);
}

static gboolean
fling_tick_cb (GtkWidget         *widget,
               GdkFrameClock     *clock,
               gpointer user_data G_GNUC_UNUSED)
{
  PrielTimeColumn *self = PRIEL_TIME_COLUMN (widget);
  double           ms = (gdk_frame_clock_get_frame_time (clock) - self->fling_start) / 1000.0;
  double           at = self->fling_from + ebb_fling_value_at (&self->fling, MAX (0, ms)) * self->fling_scale;
  gboolean         done = ms >= ebb_fling_duration (&self->fling) ||
                          (self->fling_to > self->fling_from ? at >= self->fling_to : at <= self->fling_to);
  gboolean         stay;

  g_object_ref (self);
  if (roll_to (self, done ? self->fling_to : at) && done)
    end_roll (self);
  stay = self->tick != 0;
  g_object_unref (self);
  return stay ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

/* The finger is gone, VELOCITY in rows per second. */
static void
release (PrielTimeColumn *self,
         double           velocity)
{
  double height = row_height (self);
  double from = self->offset;
  double min = self->range.min - self->value;
  double max = self->range.max - self->value;
  double distance, to;

  if (past_an_end (self, self->value)) {
    /* The speed of the finger is not the band's, and would throw the number out of the field. */
    settle (self, 0);
    return;
  }
  if (fabs (velocity) * height < self->preset.fling_min_velocity) {
    settle (self, velocity);
    return;
  }

  ebb_fling_init (&self->fling, self->preset.fling_friction, self->preset.fling_ppi);
  ebb_fling_start (&self->fling, CLAMP (velocity * height, -self->preset.fling_max_velocity, self->preset.fling_max_velocity));
  distance = ebb_fling_distance (&self->fling) / height;
  to = floor (from + distance + 0.5);
  self->fling_scale = 1 / height;
  if (!self->range.wrap && (to < min || to > max))
    /* It runs into the end at its own speed. */
    to = CLAMP (to, min, max);
  else if (distance != 0)
    /* It comes to rest on a number. */
    self->fling_scale *= (to - from) / distance;
  if (to == 0) {
    settle (self, velocity);
    return;
  }

  self->base = 0;
  if (moves_at_once (self)) {
    if (roll_to (self, to))
      end_roll (self);
    return;
  }

  self->fling_from = from;
  self->fling_to = to;
  self->fling_start = gdk_frame_clock_get_frame_time (gtk_widget_get_frame_clock (GTK_WIDGET (self)));
  self->tick = gtk_widget_add_tick_callback (GTK_WIDGET (self), fling_tick_cb, NULL, NULL);
}

/* ---- typing ---- */

static void
type_digit (PrielTimeColumn *self,
            int              digit)
{
  int number = self->value;

  end_roll (self);
  switch (priel_time_type_digit (&self->range, self->typed, digit, &number)) {
  case PRIEL_TIME_TYPED_REFUSED:
    gtk_widget_error_bell (GTK_WIDGET (self));
    return;
  case PRIEL_TIME_TYPED_MORE:
    self->typed = digit;
    self->typed_over = self->value;
    /* The 0 of a twelve-hour 09 is no hour yet. */
    if (number >= self->range.min)
      change_value (self, number);
    else
      gtk_widget_queue_draw (GTK_WIDGET (self));
    return;
  case PRIEL_TIME_TYPED_DONE:
  default: {
    gboolean moved = FALSE;

    forget_typing (self);
    change_value (self, number);
    gtk_widget_queue_draw (GTK_WIDGET (self));
    g_signal_emit (self, signals[SIGNAL_MOVE], 0, 1, &moved);
  }
  }
}

void
priel_time_column_type (PrielTimeColumn *self,
                        const char      *text)
{
  g_object_ref (self);
  for (const char *p = text; *p; p = g_utf8_next_char (p)) {
    gunichar c = g_utf8_get_char (p);
    int      digit = g_unichar_digit_value (c);
    gboolean moved = FALSE;

    if (digit >= 0) {
      type_digit (self, digit);
    } else if (c == ':') {
      forget_typing (self);
      g_signal_emit (self, signals[SIGNAL_MOVE], 0, 1, &moved);
    } else {
      gtk_widget_error_bell (GTK_WIDGET (self));
    }
  }
  g_object_unref (self);
}

static void
commit_cb (GtkIMContext *im G_GNUC_UNUSED,
           const char      *text,
           PrielTimeColumn *self)
{
  priel_time_column_type (self, text);
}

/* ---- keys ---- */

gboolean
priel_time_column_step (PrielTimeColumn *self,
                        int              delta)
{
  int value;

  end_roll (self);
  forget_typing (self);
  value = priel_time_range_step (&self->range, self->value, delta);
  if (value == self->value) {
    self->refused_count++;
    gtk_widget_error_bell (GTK_WIDGET (self));
    return FALSE;
  }
  change_value (self, value);
  return TRUE;
}

gboolean
priel_time_column_press_key (PrielTimeColumn *self,
                             guint            keyval)
{
  gboolean moved = FALSE;

  switch (keyval) {
  case GDK_KEY_Up:
  case GDK_KEY_KP_Up:
    priel_time_column_step (self, 1);
    return GDK_EVENT_STOP;
  case GDK_KEY_Down:
  case GDK_KEY_KP_Down:
    priel_time_column_step (self, -1);
    return GDK_EVENT_STOP;
  case GDK_KEY_Page_Up:
  case GDK_KEY_KP_Page_Up:
    priel_time_column_step (self, PAGE);
    return GDK_EVENT_STOP;
  case GDK_KEY_Page_Down:
  case GDK_KEY_KP_Page_Down:
    priel_time_column_step (self, -PAGE);
    return GDK_EVENT_STOP;
  case GDK_KEY_Home:
  case GDK_KEY_KP_Home:
  case GDK_KEY_End:
  case GDK_KEY_KP_End:
    end_roll (self);
    forget_typing (self);
    change_value (self, keyval == GDK_KEY_Home || keyval == GDK_KEY_KP_Home ? self->range.min : self->range.max);
    return GDK_EVENT_STOP;
  case GDK_KEY_Left:
  case GDK_KEY_KP_Left:
  case GDK_KEY_Right:
  case GDK_KEY_KP_Right:
    /* The numbers stand from left to right in every language. */
    g_signal_emit (self, signals[SIGNAL_MOVE], 0, keyval == GDK_KEY_Left || keyval == GDK_KEY_KP_Left ? -1 : 1, &moved);
    return moved;
  case GDK_KEY_BackSpace:
    if (self->typed >= 0) {
      forget_typing (self);
      change_value (self, self->typed_over);
      gtk_widget_queue_draw (GTK_WIDGET (self));
    }
    return GDK_EVENT_STOP;
  default:
    return GDK_EVENT_PROPAGATE;
  }
}

static gboolean
key_pressed_cb (GtkEventControllerKey *controller G_GNUC_UNUSED,
                guint                             keyval,
                guint keycode                     G_GNUC_UNUSED,
                GdkModifierType                   state,
                PrielTimeColumn                  *self)
{
  if (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))
    return GDK_EVENT_PROPAGATE;
  return priel_time_column_press_key (self, keyval);
}

static void
focus_enter_cb (GtkEventControllerFocus *controller G_GNUC_UNUSED,
                PrielTimeColumn                    *self)
{
  forget_typing (self);
  gtk_widget_set_state_flags (self->selection, GTK_STATE_FLAG_FOCUS_WITHIN, FALSE);
  gtk_widget_set_child_visible (self->selection, TRUE);
  if (self->editing)
    gtk_im_context_focus_in (self->im);
}

static void
focus_leave_cb (GtkEventControllerFocus *controller G_GNUC_UNUSED,
                PrielTimeColumn                    *self)
{
  forget_typing (self);
  gtk_widget_set_child_visible (self->selection, FALSE);
  gtk_widget_queue_draw (GTK_WIDGET (self));
  if (self->editing) {
    gtk_im_context_reset (self->im);
    gtk_im_context_focus_out (self->im);
  }
}

/* The focus went elsewhere in the window. A window that is only left for a while tells nothing here and
 * comes back with its keyboard, as it does for an entry. */
static void
focus_widget_cb (PrielTimeColumn *self)
{
  if (!gtk_widget_is_focus (GTK_WIDGET (self)))
    self->editing = FALSE;
}

gboolean
priel_time_column_edit (PrielTimeColumn *self,
                        GdkEvent        *event)
{
  if (!gtk_widget_grab_focus (GTK_WIDGET (self)))
    return FALSE;
  forget_typing (self);
  if (!self->editing) {
    self->editing = TRUE;
    gtk_im_context_focus_in (self->im);
  }
  gtk_im_context_activate_osk (self->im, event);
  return TRUE;
}

gboolean
priel_time_column_is_editing (PrielTimeColumn *self)
{
  return self->editing;
}

/* ---- the pointer ---- */

static gboolean
scroll_cb (GtkEventControllerScroll *controller G_GNUC_UNUSED,
           double dx                            G_GNUC_UNUSED,
           double                               dy,
           PrielTimeColumn                     *self)
{
  /* A wheel that scrolls the page must not change a number it happens to pass. */
  if (!gtk_widget_has_focus (GTK_WIDGET (self)) || dy == 0)
    return GDK_EVENT_PROPAGATE;
  priel_time_column_step (self, dy < 0 ? 1 : -1);
  return GDK_EVENT_STOP;
}

static double
event_ms (PrielTimeColumn *self)
{
  return gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (self->drag));
}

static void
drag_begin_cb (GtkGestureDrag  *drag,
               double x         G_GNUC_UNUSED,
               double y         G_GNUC_UNUSED,
               PrielTimeColumn *self)
{
  GdkDevice *device = gtk_gesture_get_device (GTK_GESTURE (drag));

  self->touch = device && gdk_device_get_source (device) == GDK_SOURCE_TOUCHSCREEN;
  self->pressed = TRUE;
  self->cancelled = FALSE;
  self->moved = FALSE;
  self->caught = self->tick || adw_animation_get_state (self->settle) == ADW_ANIMATION_PLAYING;
  stop_motion (self);
  self->rolling = FALSE;
  self->last_y = 0;
  ebb_velocity_reset (&self->velocity);
  ebb_velocity_add (&self->velocity, event_ms (self), 0);
  /* As a scale does: a drag that starts on the column is the column's, not the page's or the sheet's. */
  gtk_gesture_set_state (GTK_GESTURE (drag), GTK_EVENT_SEQUENCE_CLAIMED);
}

static void
drag_update_cb (GtkGestureDrag *drag G_GNUC_UNUSED,
                double               dx,
                double               dy,
                PrielTimeColumn     *self)
{
  double height = row_height (self);

  ebb_velocity_add (&self->velocity, event_ms (self), dy - self->last_y);
  self->last_y = dy;

  if (!self->rolling) {
    int threshold = 8;

    /* A value set from outside ended the roll; the finger starts none again. */
    if (self->moved)
      return;
    g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-dnd-drag-threshold", &threshold, NULL);
    if (!self->caught && hypot (dx, dy) < threshold)
      return;
    self->moved = TRUE;
    self->rolling = TRUE;
    forget_typing (self);
    /* The digits start where they are, not a threshold away. */
    self->origin_y = dy;
    self->origin = past_an_end (self, self->value) ? band (self, self->offset, TRUE) : self->offset;
    self->base = 0;
  }

  g_object_ref (self);
  roll_to (self, self->origin - (dy - self->origin_y) / height);
  g_object_unref (self);
}

static void
drag_cancel_cb (GtkGesture *gesture        G_GNUC_UNUSED,
                GdkEventSequence *sequence G_GNUC_UNUSED,
                PrielTimeColumn           *self)
{
  self->cancelled = TRUE;
}

static void
drag_end_cb (GtkGestureDrag  *drag,
             double dx        G_GNUC_UNUSED,
             double dy        G_GNUC_UNUSED,
             PrielTimeColumn *self)
{
  if (!self->pressed)
    return;
  self->pressed = FALSE;

  if (self->rolling && !self->cancelled) {
    release (self, -ebb_velocity_get (&self->velocity, event_ms (self)) / row_height (self));
  } else if (self->rolling || self->caught) {
    settle (self, 0);
  } else if (!self->moved && !self->cancelled) {
    priel_time_column_edit (self, gtk_event_controller_get_current_event (GTK_EVENT_CONTROLLER (drag)));
  }
}

/* ---- GtkAccessibleRange ---- */

static gboolean
accessible_set_current_value (GtkAccessibleRange *range,
                              double              value)
{
  PrielTimeColumn *self = PRIEL_TIME_COLUMN (range);

  end_roll (self);
  forget_typing (self);
  change_value (self, CLAMP ((int) round (value), self->range.min, self->range.max));
  return TRUE;
}

static void
accessible_range_init (GtkAccessibleRangeInterface *iface)
{
  iface->set_current_value = accessible_set_current_value;
}

/* ---- GtkWidget ---- */

static void
measure (GtkWidget            *widget,
         GtkOrientation        orientation,
         int for_size          G_GNUC_UNUSED,
         int                  *minimum,
         int                  *natural,
         int *minimum_baseline G_GNUC_UNUSED,
         int *natural_baseline G_GNUC_UNUSED)
{
  PrielTimeColumn *self = PRIEL_TIME_COLUMN (widget);
  int              digits, separator, height;

  measure_text (self, &digits, &separator, &height);
  if (orientation == GTK_ORIENTATION_VERTICAL) {
    *minimum = *natural = height;
  } else {
    int dpi = -1;

    /* Large text grows the digits as long as there is room, and never makes them smaller than they
     * are at 100 %. */
    g_object_get (gtk_widget_get_settings (widget), "gtk-xft-dpi", &dpi, NULL);
    *natural = digits + separator;
    *minimum = (int) ceil (*natural / MAX (1.0, dpi / 1024.0 / 96.0));
  }
}

void
priel_time_column_get_digits (PrielTimeColumn *self,
                              graphene_rect_t *bounds)
{
  int    digits, separator, height;
  double scale = self->scale;

  measure_text (self, &digits, &separator, &height);
  graphene_rect_init (bounds, separator * scale, (gtk_widget_get_height (GTK_WIDGET (self)) - height * scale) / 2,
                      digits * scale, height * scale);
}

static void
size_allocate (GtkWidget   *widget,
               int width    G_GNUC_UNUSED,
               int height   G_GNUC_UNUSED,
               int baseline G_GNUC_UNUSED)
{
  PrielTimeColumn *self = PRIEL_TIME_COLUMN (widget);
  graphene_rect_t  digits;

  priel_time_column_get_digits (self, &digits);
  gtk_widget_allocate (self->selection, (int) ceil (digits.size.width), (int) ceil (digits.size.height), -1,
                       gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (floorf (digits.origin.x), floorf (digits.origin.y))));

  /* What an on-screen keyboard must not cover. GTK sends it with the focus, and again whenever the
   * column moves in the window. */
  graphene_rect_round_extents (&digits, &digits);
  gtk_im_context_set_cursor_location (self->im, &(GdkRectangle){ (int) digits.origin.x, (int) digits.origin.y, (int) digits.size.width, (int) digits.size.height });
}

static void
append_text (GtkWidget   *widget,
             GtkSnapshot *snapshot,
             PangoLayout *layout,
             double       x,
             double       y)
{
  GdkRGBA color;

  gtk_widget_get_color (widget, &color);
  gtk_snapshot_save (snapshot);
  gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (x, y));
  gtk_snapshot_append_layout (snapshot, layout, &color);
  gtk_snapshot_restore (snapshot);
}

static void
snapshot (GtkWidget   *widget,
          GtkSnapshot *snapshot)
{
  PrielTimeColumn *self = PRIEL_TIME_COLUMN (widget);
  int              digits, separator, height;
  double           scale = self->scale;

  measure_text (self, &digits, &separator, &height);
  gtk_widget_snapshot_child (widget, self->selection, snapshot);

  gtk_snapshot_save (snapshot);
  gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (0, (gtk_widget_get_height (widget) - height * scale) / 2));
  gtk_snapshot_scale (snapshot, scale, scale);

  if (self->separator) {
    g_autoptr (PangoLayout) colon = make_layout (self, SEPARATOR);

    append_text (widget, snapshot, colon, 0, 0);
  }

  for (int row = -1; row <= 1; row++) {
    g_autoptr (PangoLayout) number = NULL;
    double y = row - self->offset;

    if (fabs (y) >= 1)
      continue;
    /* No number stands past an end. */
    if (!self->range.wrap && (self->value + row < self->range.min || self->value + row > self->range.max))
      continue;
    /* A first 0 shows although it is no hour yet. */
    number = make_number (self, row == 0 && self->typed >= 0 ? self->typed : priel_time_range_step (&self->range, self->value, row));
    append_text (widget, snapshot, number, separator, y * height);
  }
  gtk_snapshot_restore (snapshot);
}

static void
realize (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_time_column_parent_class)->realize (widget);
  gtk_im_context_set_client_widget (PRIEL_TIME_COLUMN (widget)->im, widget);
}

static void
unrealize (GtkWidget *widget)
{
  gtk_im_context_set_client_widget (PRIEL_TIME_COLUMN (widget)->im, NULL);
  GTK_WIDGET_CLASS (priel_time_column_parent_class)->unrealize (widget);
}

static void
root (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_time_column_parent_class)->root (widget);
  g_signal_connect_object (gtk_widget_get_root (widget), "notify::focus-widget", G_CALLBACK (focus_widget_cb), widget,
                           G_CONNECT_SWAPPED);
}

static void
unroot (GtkWidget *widget)
{
  g_signal_handlers_disconnect_by_func (gtk_widget_get_root (widget), focus_widget_cb, widget);
  PRIEL_TIME_COLUMN (widget)->editing = FALSE;
  GTK_WIDGET_CLASS (priel_time_column_parent_class)->unroot (widget);
}

static void
unmap (GtkWidget *widget)
{
  end_roll (PRIEL_TIME_COLUMN (widget));
  GTK_WIDGET_CLASS (priel_time_column_parent_class)->unmap (widget);
}

static void
dispose (GObject *object)
{
  PrielTimeColumn *self = PRIEL_TIME_COLUMN (object);

  if (self->settle)
    adw_animation_reset (self->settle);
  g_clear_object (&self->settle);
  g_clear_object (&self->im);
  g_clear_pointer (&self->selection, gtk_widget_unparent);
  g_clear_pointer (&self->haptics, ebb_haptics_free);

  G_OBJECT_CLASS (priel_time_column_parent_class)->dispose (object);
}

static void
priel_time_column_class_init (PrielTimeColumnClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;

  widget_class->measure = measure;
  widget_class->size_allocate = size_allocate;
  widget_class->snapshot = snapshot;
  widget_class->realize = realize;
  widget_class->unrealize = unrealize;
  widget_class->root = root;
  widget_class->unroot = unroot;
  widget_class->unmap = unmap;

  signals[SIGNAL_CHANGED] = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                          G_TYPE_NONE, 0);
  signals[SIGNAL_MOVE] = g_signal_new ("move", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                       g_signal_accumulator_true_handled, NULL, NULL, G_TYPE_BOOLEAN, 1, G_TYPE_INT);

  gtk_widget_class_set_css_name (widget_class, "time-column");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_SPIN_BUTTON);
}

static void
priel_time_column_init (PrielTimeColumn *self)
{
  GtkWidget          *widget = GTK_WIDGET (self);
  GtkEventController *controller;
  AdwAnimationTarget *target;
  EbbPreset           preset;

  self->range = (PrielTimeRange){ 0, 59, 59, TRUE };
  self->typed = -1;
  self->scale = 1;
  priel_adwaita_scroll_preset (&self->preset);
  priel_adwaita_preset (TRUE, &preset);
  self->band_c = preset.rubber_band_c;
  ebb_velocity_init (&self->velocity, self->preset.velocity_estimator, self->preset.velocity_window_ms, self->preset.velocity_idle_gap_ms);
  self->velocity.from_release = self->preset.velocity_from_release;

  gtk_widget_set_focusable (widget, TRUE);
  gtk_widget_set_overflow (widget, GTK_OVERFLOW_HIDDEN);

  self->selection = g_object_new (ADW_TYPE_BIN, "css-name", "selection", "can-target", FALSE, NULL);
  gtk_widget_set_parent (self->selection, widget);
  gtk_widget_set_child_visible (self->selection, FALSE);

  /* Adwaita's navigation spring; it clamps, because past the number there would be another one. */
  target = adw_callback_animation_target_new ((AdwAnimationTargetFunc) settle_cb, self, NULL);
  self->settle = adw_spring_animation_new (widget, 0, 0, adw_spring_params_new (1, 1, 1000), target);
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (self->settle), TRUE);
  g_signal_connect (self->settle, "done", G_CALLBACK (settle_done_cb), self);

  self->im = gtk_im_multicontext_new ();
  g_object_set (self->im, "input-purpose", GTK_INPUT_PURPOSE_DIGITS, "input-hints", GTK_INPUT_HINT_NO_EMOJI, NULL);
  g_signal_connect (self->im, "commit", G_CALLBACK (commit_cb), self);

  controller = gtk_event_controller_key_new ();
  gtk_event_controller_key_set_im_context (GTK_EVENT_CONTROLLER_KEY (controller), self->im);
  g_signal_connect (controller, "key-pressed", G_CALLBACK (key_pressed_cb), self);
  gtk_widget_add_controller (widget, controller);

  controller = gtk_event_controller_focus_new ();
  g_signal_connect (controller, "enter", G_CALLBACK (focus_enter_cb), self);
  g_signal_connect (controller, "leave", G_CALLBACK (focus_leave_cb), self);
  gtk_widget_add_controller (widget, controller);

  controller = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_VERTICAL | GTK_EVENT_CONTROLLER_SCROLL_DISCRETE);
  g_signal_connect (controller, "scroll", G_CALLBACK (scroll_cb), self);
  gtk_widget_add_controller (widget, controller);

  self->drag = gtk_gesture_drag_new ();
  g_signal_connect (self->drag, "drag-begin", G_CALLBACK (drag_begin_cb), self);
  g_signal_connect (self->drag, "drag-update", G_CALLBACK (drag_update_cb), self);
  g_signal_connect (self->drag, "cancel", G_CALLBACK (drag_cancel_cb), self);
  g_signal_connect (self->drag, "drag-end", G_CALLBACK (drag_end_cb), self);
  gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (self->drag));

  update_accessible (self);
}

GtkWidget *
priel_time_column_new (const char *name,
                       gboolean    separator)
{
  PrielTimeColumn *self = g_object_new (PRIEL_TYPE_TIME_COLUMN, NULL);

  self->separator = separator;
  gtk_accessible_update_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1);
  return GTK_WIDGET (self);
}

void
priel_time_column_set_range (PrielTimeColumn      *self,
                             const PrielTimeRange *range)
{
  end_roll (self);
  forget_typing (self);
  self->range = *range;
  self->value = CLAMP (self->value, range->min, range->max);
  update_accessible (self);
}

int
priel_time_column_get_value (PrielTimeColumn *self)
{
  return self->value;
}

void
priel_time_column_set_value (PrielTimeColumn *self,
                             int              value)
{
  if (self->value == value)
    return;

  end_roll (self);
  forget_typing (self);
  self->value = value;
  update_accessible (self);
}

void
priel_time_column_set_scale (PrielTimeColumn *self,
                             double           scale)
{
  self->scale = scale;
}

gboolean
priel_time_column_is_moving (PrielTimeColumn *self)
{
  return self->tick || adw_animation_get_state (self->settle) == ADW_ANIMATION_PLAYING;
}

double
priel_time_column_get_offset (PrielTimeColumn *self)
{
  return self->offset;
}

guint
priel_time_column_get_refused_count (PrielTimeColumn *self)
{
  return self->refused_count;
}

guint
priel_time_column_get_haptic_count (PrielTimeColumn *self)
{
  return self->haptic_count;
}
