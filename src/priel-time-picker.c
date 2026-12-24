/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-time-picker-private.h"

#include <adwaita.h>
#include <math.h>

#include "priel-stylesheet-private.h"

#define _(s) g_dgettext ("priel", s)

/**
 * PrielTimePicker:
 *
 * Chooses a time of the day or a duration.
 *
 * The hours, minutes and, on demand, seconds stand in one field, with an arrow above and below each
 * number. A finger or a pointer that drags a number up or down rolls it, and a flick keeps it
 * rolling. A tap on a number, or the focus, makes it ready for typing: the first digit replaces it,
 * and after the hours the focus goes on to the minutes.
 *
 * The whole value is [property@Priel.TimePicker:seconds], notified with every number that goes by
 * and with every digit. It is current at any time: there is nothing to confirm.
 *
 * An app reads from the desktop's settings whether to set
 * [property@Priel.TimePicker:twelve-hour]. The numbers stand from left to right in every language.
 *
 * # CSS nodes
 *
 * ```
 * time-picker
 * ├── entry
 * │   ├── time-column
 * │   │   ╰── selection
 * │   ┊
 * ├── button.circular.flat        two for each column
 * ┊
 * ╰── toggle-group.flat.vertical  only in the twelve-hour clock
 * ```
 *
 * # Accessibility
 *
 * The picker has the `GROUP` role. Each number has the `SPIN_BUTTON` role with its name, value and
 * limits, and assistive technology can set it.
 */

/* How long an arrow is held before it repeats is GTK's long press. This is how fast, in ms, as in
 * GtkSpinButton (gtkspinbutton.c, TIMEOUT_REPEAT). */
#define ARROW_REPEAT_MS 50

/* Adwaita's spacing step between a control and what belongs to it. */
#define SPACING 6

#define DAY (24 * 60 * 60)
#define LONGEST (99 * 60 * 60 + 59 * 60 + 59)

struct _PrielTimePicker
{
  GtkWidget parent_instance;

  GtkWidget *field;
  GtkWidget *columns[PRIEL_TIME_N_COLUMNS];
  GtkWidget *arrows[PRIEL_TIME_N_COLUMNS][2]; /* down, up */
  GtkWidget *half;                            /* AM and PM */

  int                 seconds;
  PrielTimePickerMode mode;
  gboolean            show_seconds;
  gboolean            twelve_hour;
  gboolean            activates_default;

  gboolean syncing;
  guint    repeat;
  int      repeat_unit;
  int      repeat_delta;
};

enum {
  PROP_0,
  PROP_SECONDS,
  PROP_MODE,
  PROP_SHOW_SECONDS,
  PROP_TWELVE_HOUR,
  PROP_ACTIVATES_DEFAULT,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

G_DEFINE_ENUM_TYPE (PrielTimePickerMode, priel_time_picker_mode, G_DEFINE_ENUM_VALUE (PRIEL_TIME_PICKER_MODE_TIME, "time"), G_DEFINE_ENUM_VALUE (PRIEL_TIME_PICKER_MODE_DURATION, "duration"))

G_DEFINE_FINAL_TYPE (PrielTimePicker, priel_time_picker, GTK_TYPE_WIDGET)

/* ---- the values ---- */

int
priel_time_get_unit (int           seconds,
                     PrielTimeUnit unit,
                     gboolean      twelve_hour)
{
  int hours = seconds / 3600;

  switch (unit) {
  case PRIEL_TIME_HOURS:
    if (twelve_hour)
      return hours % 12 == 0 ? 12 : hours % 12;
    return hours;
  case PRIEL_TIME_MINUTES:
    return seconds / 60 % 60;
  case PRIEL_TIME_SECONDS:
  case PRIEL_TIME_N_COLUMNS:
  default:
    return seconds % 60;
  }
}

static int
clamp_seconds (PrielTimePickerMode mode,
               int                 seconds)
{
  return CLAMP (seconds, 0, mode == PRIEL_TIME_PICKER_MODE_DURATION ? LONGEST : DAY - 1);
}

int
priel_time_put_unit (int                 seconds,
                     PrielTimeUnit       unit,
                     int                 number,
                     PrielTimePickerMode mode,
                     gboolean            twelve_hour)
{
  int size = unit == PRIEL_TIME_HOURS ? 3600 : unit == PRIEL_TIME_MINUTES ? 60
                                                                          : 1;
  int hours = seconds / 3600;

  if (unit == PRIEL_TIME_HOURS && twelve_hour)
    /* 12 is the 0 of its half of the day. */
    number = number % 12 + (hours >= 12 ? 12 : 0);
  /* More than 59 minutes or seconds of a duration are carried by the sum. */
  return clamp_seconds (mode, seconds + (number - priel_time_get_unit (seconds, unit, FALSE)) * size);
}

/* ---- helpers ---- */

static gboolean
uses_halves (PrielTimePicker *self)
{
  return self->twelve_hour && self->mode == PRIEL_TIME_PICKER_MODE_TIME;
}

static void
sync_values (PrielTimePicker *self)
{
  self->syncing = TRUE;
  for (int unit = 0; unit < PRIEL_TIME_N_COLUMNS; unit++)
    priel_time_column_set_value (PRIEL_TIME_COLUMN (self->columns[unit]),
                                 priel_time_get_unit (self->seconds, unit, uses_halves (self)));
  adw_toggle_group_set_active_name (ADW_TOGGLE_GROUP (self->half), self->seconds >= DAY / 2 ? "pm" : "am");
  self->syncing = FALSE;
}

static void
take_seconds (PrielTimePicker *self,
              int              seconds)
{
  seconds = clamp_seconds (self->mode, seconds);
  if (self->seconds == seconds) {
    /* A 99:59:59 that was to become longer: the column shows what it is. */
    sync_values (self);
    return;
  }
  self->seconds = seconds;
  sync_values (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_SECONDS]);
}

static void
sync_shape (PrielTimePicker *self)
{
  gboolean       duration = self->mode == PRIEL_TIME_PICKER_MODE_DURATION;
  PrielTimeRange hours = { 0, 23, 23, TRUE };
  PrielTimeRange parts = { 0, 59, 59, TRUE };

  if (duration) {
    hours = (PrielTimeRange){ 0, 99, 99, FALSE };
    parts.typed_max = 99;
  } else if (self->twelve_hour) {
    hours = (PrielTimeRange){ 1, 12, 12, TRUE };
  }

  self->syncing = TRUE;
  priel_time_column_set_range (PRIEL_TIME_COLUMN (self->columns[PRIEL_TIME_HOURS]), &hours);
  priel_time_column_set_range (PRIEL_TIME_COLUMN (self->columns[PRIEL_TIME_MINUTES]), &parts);
  priel_time_column_set_range (PRIEL_TIME_COLUMN (self->columns[PRIEL_TIME_SECONDS]), &parts);
  self->syncing = FALSE;

  gtk_widget_set_visible (self->columns[PRIEL_TIME_SECONDS], self->show_seconds);
  gtk_widget_set_visible (self->arrows[PRIEL_TIME_SECONDS][0], self->show_seconds);
  gtk_widget_set_visible (self->arrows[PRIEL_TIME_SECONDS][1], self->show_seconds);
  gtk_widget_set_visible (self->half, uses_halves (self));
  gtk_accessible_update_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                  duration ? _ ("Duration") : _ ("Time"), -1);
  sync_values (self);
}

/* ---- the columns ---- */

static int
unit_of (PrielTimePicker *self,
         gpointer         column)
{
  int unit = 0;

  while (self->columns[unit] != column)
    unit++;
  return unit;
}

static void
column_changed_cb (PrielTimeColumn *column,
                   PrielTimePicker *self)
{
  if (!self->syncing)
    take_seconds (self, priel_time_put_unit (self->seconds, unit_of (self, column), priel_time_column_get_value (column),
                                             self->mode, uses_halves (self)));
}

static gboolean
column_move_cb (PrielTimeColumn *column,
                int              direction,
                PrielTimePicker *self)
{
  int unit = unit_of (self, column) + direction;

  if (unit < 0 || unit >= PRIEL_TIME_N_COLUMNS || !gtk_widget_get_visible (self->columns[unit]))
    return FALSE;
  /* The phone's keyboard stays up from one number to the next. */
  if (priel_time_column_is_editing (column))
    return priel_time_column_edit (PRIEL_TIME_COLUMN (self->columns[unit]), NULL);
  return gtk_widget_grab_focus (self->columns[unit]);
}

/* ---- AM and PM ---- */

static void
half_changed_cb (AdwToggleGroup   *group,
                 GParamSpec *pspec G_GNUC_UNUSED,
                 PrielTimePicker  *self)
{
  if (!self->syncing && uses_halves (self))
    take_seconds (self, self->seconds % (DAY / 2) + (g_strcmp0 (adw_toggle_group_get_active_name (group), "pm") == 0 ? DAY / 2 : 0));
}

static void
add_half (PrielTimePicker *self,
          const char      *name,
          int              hour,
          const char      *fallback)
{
  g_autoptr (GDateTime) at = g_date_time_new_utc (2000, 1, 1, hour, 0, 0);
  g_autofree char *text = g_date_time_format (at, "%p");
  AdwToggle       *toggle = adw_toggle_new ();

  adw_toggle_set_name (toggle, name);
  /* A locale with the 24-hour clock may have no names for the halves. */
  adw_toggle_set_label (toggle, text && *text ? text : fallback);
  adw_toggle_group_add (ADW_TOGGLE_GROUP (self->half), toggle);
}

/* ---- the arrows ---- */

static void
stop_repeat (PrielTimePicker *self)
{
  g_clear_handle_id (&self->repeat, g_source_remove);
}

static gboolean
repeat_cb (gpointer user_data)
{
  PrielTimePicker *self = user_data;
  gboolean         stepped;

  g_object_ref (self);
  stepped = priel_time_column_step (PRIEL_TIME_COLUMN (self->columns[self->repeat_unit]), self->repeat_delta);
  if (!stepped)
    /* The end of the range says so once. */
    self->repeat = 0;
  g_object_unref (self);
  return stepped ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

static void
find_arrow (PrielTimePicker *self,
            GtkWidget       *button,
            int             *unit,
            int             *delta)
{
  for (*unit = 0;; (*unit)++) {
    if (self->arrows[*unit][0] == button || self->arrows[*unit][1] == button) {
      *delta = self->arrows[*unit][1] == button ? 1 : -1;
      return;
    }
  }
}

static void
arrow_clicked_cb (GtkWidget       *button,
                  PrielTimePicker *self)
{
  int unit, delta;

  find_arrow (self, button, &unit, &delta);
  priel_time_column_step (PRIEL_TIME_COLUMN (self->columns[unit]), delta);
}

static void
arrow_held_cb (GtkGesture      *gesture,
               double x         G_GNUC_UNUSED,
               double y         G_GNUC_UNUSED,
               PrielTimePicker *self)
{
  GtkWidget *button = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));

  /* The button must not click as well when it is let go. */
  gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_CLAIMED);
  stop_repeat (self);
  find_arrow (self, button, &self->repeat_unit, &self->repeat_delta);
  self->repeat = g_timeout_add (ARROW_REPEAT_MS, repeat_cb, self);
}

static void
arrow_let_go_cb (GtkGesture *gesture        G_GNUC_UNUSED,
                 GdkEventSequence *sequence G_GNUC_UNUSED,
                 PrielTimePicker           *self)
{
  stop_repeat (self);
}

static GtkWidget *
make_arrow (PrielTimePicker *self,
            gboolean         up,
            const char      *name)
{
  GtkWidget  *button = gtk_button_new_from_icon_name (up ? "go-up-symbolic" : "go-down-symbolic");
  GtkGesture *held = gtk_gesture_long_press_new ();

  gtk_widget_add_css_class (button, "flat");
  gtk_widget_add_css_class (button, "circular");
  /* The number is the focus stop, and has the arrow keys. */
  gtk_widget_set_can_focus (button, FALSE);
  gtk_widget_set_focus_on_click (button, FALSE);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1);
  g_signal_connect (button, "clicked", G_CALLBACK (arrow_clicked_cb), self);

  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (held), GTK_PHASE_CAPTURE);
  g_signal_connect (held, "pressed", G_CALLBACK (arrow_held_cb), self);
  g_signal_connect (held, "end", G_CALLBACK (arrow_let_go_cb), self);
  gtk_widget_add_controller (button, GTK_EVENT_CONTROLLER (held));

  gtk_widget_set_parent (button, GTK_WIDGET (self));
  return button;
}

/* ---- the field ---- */

static void
field_measure (GtkWidget            *field,
               GtkOrientation        orientation,
               int for_size          G_GNUC_UNUSED,
               int                  *minimum,
               int                  *natural,
               int *minimum_baseline G_GNUC_UNUSED,
               int *natural_baseline G_GNUC_UNUSED)
{
  *minimum = *natural = 0;
  for (GtkWidget *child = gtk_widget_get_first_child (field); child; child = gtk_widget_get_next_sibling (child)) {
    int min, nat;

    if (!gtk_widget_should_layout (child))
      continue;
    gtk_widget_measure (child, orientation, -1, &min, &nat, NULL, NULL);
    *minimum = orientation == GTK_ORIENTATION_HORIZONTAL ? *minimum + min : MAX (*minimum, min);
    *natural = orientation == GTK_ORIENTATION_HORIZONTAL ? *natural + nat : MAX (*natural, nat);
  }
}

/* A box would shrink its children by different amounts, and one number would be larger than the next. */
static void
field_allocate (GtkWidget   *field,
                int          width,
                int          height,
                int baseline G_GNUC_UNUSED)
{
  int    minimum, natural, done = 0;
  double scale;

  field_measure (field, GTK_ORIENTATION_HORIZONTAL, -1, &minimum, &natural, NULL, NULL);
  scale = MIN (1.0, (double) width / MAX (1, natural));
  for (GtkWidget *child = gtk_widget_get_first_child (field); child; child = gtk_widget_get_next_sibling (child)) {
    int nat, x;

    if (!gtk_widget_should_layout (child))
      continue;
    gtk_widget_measure (child, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &nat, NULL, NULL);
    x = (int) round (done * scale);
    done += nat;
    priel_time_column_set_scale (PRIEL_TIME_COLUMN (child), scale);
    gtk_widget_allocate (child, (int) round (done * scale) - x, height, -1,
                         gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (x, 0)));
  }
}

/* ---- GtkWidget ---- */

static void
measure_child (GtkWidget     *child,
               GtkOrientation orientation,
               int           *minimum,
               int           *natural)
{
  *minimum = *natural = 0;
  if (gtk_widget_should_layout (child))
    gtk_widget_measure (child, orientation, -1, minimum, natural, NULL, NULL);
}

static void
measure (GtkWidget            *widget,
         GtkOrientation        orientation,
         int for_size          G_GNUC_UNUSED,
         int                  *minimum,
         int                  *natural,
         int *minimum_baseline G_GNUC_UNUSED,
         int *natural_baseline G_GNUC_UNUSED)
{
  PrielTimePicker *self = PRIEL_TIME_PICKER (widget);
  int              half_min, half_nat, arrow;

  measure_child (self->field, orientation, minimum, natural);
  measure_child (self->half, orientation, &half_min, &half_nat);
  if (orientation == GTK_ORIENTATION_HORIZONTAL) {
    *minimum += half_min ? SPACING + half_min : 0;
    *natural += half_nat ? SPACING + half_nat : 0;
    return;
  }

  measure_child (self->arrows[0][0], orientation, &arrow, &arrow);
  *minimum = MAX (*minimum + 2 * (arrow + SPACING), half_min);
  *natural = MAX (*natural + 2 * (arrow + SPACING), half_nat);
}

static void
allocate_at (GtkWidget *child,
             int        x,
             int        y,
             int        width,
             int        height)
{
  gtk_widget_allocate (child, width, height, -1, gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (x, y)));
}

static void
size_allocate (GtkWidget   *widget,
               int          width,
               int          height,
               int baseline G_GNUC_UNUSED)
{
  PrielTimePicker *self = PRIEL_TIME_PICKER (widget);
  gboolean         rtl = gtk_widget_get_direction (widget) == GTK_TEXT_DIR_RTL;
  int              field, half, field_height, half_height, arrow, ignored, x, y;

  measure_child (self->half, GTK_ORIENTATION_HORIZONTAL, &ignored, &half);
  measure_child (self->half, GTK_ORIENTATION_VERTICAL, &ignored, &half_height);
  measure_child (self->field, GTK_ORIENTATION_HORIZONTAL, &ignored, &field);
  measure_child (self->field, GTK_ORIENTATION_VERTICAL, &ignored, &field_height);
  measure_child (self->arrows[0][0], GTK_ORIENTATION_VERTICAL, &ignored, &arrow);

  field = MIN (field, width - (half ? half + SPACING : 0));
  x = (width - field - (half ? half + SPACING : 0)) / 2;
  y = (height - field_height) / 2;
  if (half) {
    allocate_at (self->half, rtl ? x : x + field + SPACING, (height - half_height) / 2, half, half_height);
    x += rtl ? half + SPACING : 0;
  }
  allocate_at (self->field, x, y, field, field_height);

  /* The arrows stand over the digits, wherever the field put them, on the pixel GTK centres on. */
  for (int unit = 0; unit < PRIEL_TIME_N_COLUMNS; unit++) {
    graphene_rect_t  digits;
    graphene_point_t middle;

    if (!gtk_widget_should_layout (self->arrows[unit][0]))
      continue;
    priel_time_column_get_digits (PRIEL_TIME_COLUMN (self->columns[unit]), &digits);
    if (!gtk_widget_compute_point (self->columns[unit], widget,
                                   &GRAPHENE_POINT_INIT (digits.origin.x + digits.size.width / 2, 0), &middle))
      continue;
    allocate_at (self->arrows[unit][1], (int) floorf (middle.x - arrow / 2.0f), y - SPACING - arrow, arrow, arrow);
    allocate_at (self->arrows[unit][0], (int) floorf (middle.x - arrow / 2.0f), y + field_height + SPACING, arrow, arrow);
  }
}

static gboolean
grab_focus (GtkWidget *widget)
{
  return gtk_widget_grab_focus (PRIEL_TIME_PICKER (widget)->columns[PRIEL_TIME_HOURS]);
}

static void
root (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_time_picker_parent_class)->root (widget);

  priel_stylesheet_add (gtk_widget_get_display (widget), "time-picker");
}

static void
unmap (GtkWidget *widget)
{
  stop_repeat (PRIEL_TIME_PICKER (widget));
  GTK_WIDGET_CLASS (priel_time_picker_parent_class)->unmap (widget);
}

static void
dispose (GObject *object)
{
  PrielTimePicker *self = PRIEL_TIME_PICKER (object);
  GtkWidget       *child;

  stop_repeat (self);
  if (self->field)
    while ((child = gtk_widget_get_first_child (self->field)))
      gtk_widget_unparent (child);
  self->field = NULL;
  while ((child = gtk_widget_get_first_child (GTK_WIDGET (self))))
    gtk_widget_unparent (child);

  G_OBJECT_CLASS (priel_time_picker_parent_class)->dispose (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielTimePicker *self = PRIEL_TIME_PICKER (object);

  switch (prop_id) {
  case PROP_SECONDS:
    g_value_set_int (value, self->seconds);
    break;
  case PROP_MODE:
    g_value_set_enum (value, self->mode);
    break;
  case PROP_SHOW_SECONDS:
    g_value_set_boolean (value, self->show_seconds);
    break;
  case PROP_TWELVE_HOUR:
    g_value_set_boolean (value, self->twelve_hour);
    break;
  case PROP_ACTIVATES_DEFAULT:
    g_value_set_boolean (value, self->activates_default);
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
  PrielTimePicker *self = PRIEL_TIME_PICKER (object);

  switch (prop_id) {
  case PROP_SECONDS:
    priel_time_picker_set_seconds (self, g_value_get_int (value));
    break;
  case PROP_MODE:
    priel_time_picker_set_mode (self, g_value_get_enum (value));
    break;
  case PROP_SHOW_SECONDS:
    priel_time_picker_set_show_seconds (self, g_value_get_boolean (value));
    break;
  case PROP_TWELVE_HOUR:
    priel_time_picker_set_twelve_hour (self, g_value_get_boolean (value));
    break;
  case PROP_ACTIVATES_DEFAULT:
    priel_time_picker_set_activates_default (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static gboolean
enter_cb (GtkWidget     *widget,
          GVariant *args G_GNUC_UNUSED,
          gpointer data  G_GNUC_UNUSED)
{
  if (!PRIEL_TIME_PICKER (widget)->activates_default)
    return GDK_EVENT_PROPAGATE;

  gtk_widget_activate_default (widget);
  return GDK_EVENT_STOP;
}

static void
priel_time_picker_class_init (PrielTimePickerClass *klass)
{
  static const guint enters[] = { GDK_KEY_Return, GDK_KEY_ISO_Enter, GDK_KEY_KP_Enter };

  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  widget_class->measure = measure;
  widget_class->size_allocate = size_allocate;
  widget_class->grab_focus = grab_focus;
  widget_class->root = root;
  widget_class->unmap = unmap;

  /**
   * PrielTimePicker:seconds:
   *
   * The time in seconds: since midnight, or the duration.
   *
   * Notified while a number rolls and while it is typed. A value from outside shows at once and ends
   * a roll. What the columns do not show, such as the seconds of a time without them, is kept.
   */
  props[PROP_SECONDS] = g_param_spec_int ("seconds", NULL, NULL, 0, LONGEST, 0,
                                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielTimePicker:mode:
   *
   * Whether a time of the day or a duration is chosen.
   *
   * A duration goes up to 99:59:59 and does not wrap from there to 0. 90 typed as its minutes become
   * 1 hour and 30 minutes.
   */
  /* At construction, so that a longer value may stand before the mode in a list of properties. */
  props[PROP_MODE] = g_param_spec_enum ("mode", NULL, NULL, PRIEL_TYPE_TIME_PICKER_MODE, PRIEL_TIME_PICKER_MODE_TIME,
                                        G_PARAM_CONSTRUCT | G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielTimePicker:show-seconds:
   *
   * Whether the seconds have a column.
   */
  props[PROP_SHOW_SECONDS] = g_param_spec_boolean ("show-seconds", NULL, NULL, FALSE,
                                                   G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielTimePicker:twelve-hour:
   *
   * Whether a time of the day is shown in the twelve-hour clock, with AM and PM. A duration ignores
   * it. The value stays the seconds since midnight.
   */
  props[PROP_TWELVE_HOUR] = g_param_spec_boolean ("twelve-hour", NULL, NULL, FALSE,
                                                  G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielTimePicker:activates-default:
   *
   * Whether Enter in a number activates the default widget of the dialog or the window, as in a
   * [class@Gtk.Entry].
   *
   * Set it when the time is all that the dialog asks for.
   */
  props[PROP_ACTIVATES_DEFAULT] = g_param_spec_boolean ("activates-default", NULL, NULL, FALSE,
                                                        G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  for (guint i = 0; i < G_N_ELEMENTS (enters); i++)
    gtk_widget_class_add_binding (widget_class, enters[i], GDK_NO_MODIFIER_MASK, enter_cb, NULL);

  gtk_widget_class_set_css_name (widget_class, "time-picker");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GROUP);
}

static void
priel_time_picker_init (PrielTimePicker *self)
{
  const char *names[] = { _ ("Hours"), _ ("Minutes"), _ ("Seconds") };
  const char *more[] = { _ ("Increase Hours"), _ ("Increase Minutes"), _ ("Increase Seconds") };
  const char *less[] = { _ ("Decrease Hours"), _ ("Decrease Minutes"), _ ("Decrease Seconds") };

  /* The entry's own node: its fill, radius and focus ring. */
  self->field = g_object_new (ADW_TYPE_BIN, "css-name", "entry", NULL);
  gtk_widget_set_layout_manager (self->field, gtk_custom_layout_new (NULL, field_measure, field_allocate));
  gtk_widget_set_direction (self->field, GTK_TEXT_DIR_LTR);
  gtk_widget_set_parent (self->field, GTK_WIDGET (self));

  for (int unit = 0; unit < PRIEL_TIME_N_COLUMNS; unit++) {
    self->columns[unit] = priel_time_column_new (names[unit], unit > 0);
    g_signal_connect (self->columns[unit], "changed", G_CALLBACK (column_changed_cb), self);
    g_signal_connect (self->columns[unit], "move", G_CALLBACK (column_move_cb), self);
    gtk_widget_set_parent (self->columns[unit], self->field);
    self->arrows[unit][1] = make_arrow (self, TRUE, more[unit]);
    self->arrows[unit][0] = make_arrow (self, FALSE, less[unit]);
  }

  self->half = adw_toggle_group_new ();
  gtk_orientable_set_orientation (GTK_ORIENTABLE (self->half), GTK_ORIENTATION_VERTICAL);
  gtk_widget_add_css_class (self->half, "flat");
  add_half (self, "am", 0, _ ("AM"));
  add_half (self, "pm", 12, _ ("PM"));
  gtk_widget_set_parent (self->half, GTK_WIDGET (self));
  g_signal_connect (self->half, "notify::active", G_CALLBACK (half_changed_cb), self);

  sync_shape (self);
}

/* ---- public API ---- */

/**
 * priel_time_picker_new:
 *
 * Creates a new `PrielTimePicker` for a time of the day, at 0:00.
 *
 * Returns: (transfer floating): the new picker
 */
GtkWidget *
priel_time_picker_new (void)
{
  return g_object_new (PRIEL_TYPE_TIME_PICKER, NULL);
}

/**
 * priel_time_picker_get_seconds:
 * @self: a time picker
 *
 * Returns: the time in seconds, since midnight or the duration
 */
int
priel_time_picker_get_seconds (PrielTimePicker *self)
{
  g_return_val_if_fail (PRIEL_IS_TIME_PICKER (self), 0);

  return self->seconds;
}

/**
 * priel_time_picker_set_seconds:
 * @self: a time picker
 * @seconds: the time in seconds, since midnight or the duration
 *
 * Sets the time. It shows at once, and is held to the longest value of the mode.
 */
void
priel_time_picker_set_seconds (PrielTimePicker *self,
                               int              seconds)
{
  g_return_if_fail (PRIEL_IS_TIME_PICKER (self));

  take_seconds (self, seconds);
}

/**
 * priel_time_picker_get_mode:
 * @self: a time picker
 *
 * Returns: whether a time of the day or a duration is chosen
 */
PrielTimePickerMode
priel_time_picker_get_mode (PrielTimePicker *self)
{
  g_return_val_if_fail (PRIEL_IS_TIME_PICKER (self), PRIEL_TIME_PICKER_MODE_TIME);

  return self->mode;
}

/**
 * priel_time_picker_set_mode:
 * @self: a time picker
 * @mode: what to choose
 *
 * Sets whether a time of the day or a duration is chosen. A duration of a day and more becomes the
 * last second of the day.
 */
void
priel_time_picker_set_mode (PrielTimePicker    *self,
                            PrielTimePickerMode mode)
{
  g_return_if_fail (PRIEL_IS_TIME_PICKER (self));

  if (self->mode == mode)
    return;

  g_object_freeze_notify (G_OBJECT (self));
  self->mode = mode;
  sync_shape (self);
  take_seconds (self, self->seconds);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_MODE]);
  g_object_thaw_notify (G_OBJECT (self));
}

/**
 * priel_time_picker_get_show_seconds:
 * @self: a time picker
 *
 * Returns: whether the seconds have a column
 */
gboolean
priel_time_picker_get_show_seconds (PrielTimePicker *self)
{
  g_return_val_if_fail (PRIEL_IS_TIME_PICKER (self), FALSE);

  return self->show_seconds;
}

/**
 * priel_time_picker_set_show_seconds:
 * @self: a time picker
 * @show_seconds: whether the seconds have a column
 *
 * Shows or hides the seconds. Hidden, they keep their value.
 */
void
priel_time_picker_set_show_seconds (PrielTimePicker *self,
                                    gboolean         show_seconds)
{
  g_return_if_fail (PRIEL_IS_TIME_PICKER (self));

  show_seconds = !!show_seconds;
  if (self->show_seconds == show_seconds)
    return;

  self->show_seconds = show_seconds;
  sync_shape (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_SHOW_SECONDS]);
}

/**
 * priel_time_picker_get_twelve_hour:
 * @self: a time picker
 *
 * Returns: whether a time of the day is shown in the twelve-hour clock
 */
gboolean
priel_time_picker_get_twelve_hour (PrielTimePicker *self)
{
  g_return_val_if_fail (PRIEL_IS_TIME_PICKER (self), FALSE);

  return self->twelve_hour;
}

/**
 * priel_time_picker_set_twelve_hour:
 * @self: a time picker
 * @twelve_hour: whether to show the twelve-hour clock
 *
 * Sets whether a time of the day is shown in the twelve-hour clock, with AM and PM.
 */
void
priel_time_picker_set_twelve_hour (PrielTimePicker *self,
                                   gboolean         twelve_hour)
{
  g_return_if_fail (PRIEL_IS_TIME_PICKER (self));

  twelve_hour = !!twelve_hour;
  if (self->twelve_hour == twelve_hour)
    return;

  self->twelve_hour = twelve_hour;
  sync_shape (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_TWELVE_HOUR]);
}

/**
 * priel_time_picker_get_activates_default:
 * @self: a time picker
 *
 * Returns: whether Enter activates the default widget
 */
gboolean
priel_time_picker_get_activates_default (PrielTimePicker *self)
{
  g_return_val_if_fail (PRIEL_IS_TIME_PICKER (self), FALSE);

  return self->activates_default;
}

/**
 * priel_time_picker_set_activates_default:
 * @self: a time picker
 * @activates_default: whether Enter activates the default widget
 *
 * Sets whether Enter in a number activates the default widget of the dialog or the window, such as
 * the one of [property@Adw.Dialog:default-widget].
 */
void
priel_time_picker_set_activates_default (PrielTimePicker *self,
                                         gboolean         activates_default)
{
  g_return_if_fail (PRIEL_IS_TIME_PICKER (self));

  activates_default = !!activates_default;
  if (self->activates_default == activates_default)
    return;

  self->activates_default = activates_default;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ACTIVATES_DEFAULT]);
}

/* ---- the test seam ---- */

PrielTimeColumn *
priel_time_picker_get_column (PrielTimePicker *self,
                              PrielTimeUnit    unit)
{
  return PRIEL_TIME_COLUMN (self->columns[unit]);
}

GtkWidget *
priel_time_picker_get_field (PrielTimePicker *self)
{
  return self->field;
}

GtkWidget *
priel_time_picker_get_arrow (PrielTimePicker *self,
                             PrielTimeUnit    unit,
                             gboolean         up)
{
  return self->arrows[unit][up ? 1 : 0];
}

GtkWidget *
priel_time_picker_get_half (PrielTimePicker *self)
{
  return self->half;
}
