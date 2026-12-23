/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-clock.h"

#include <glib/gi18n.h>
#include <math.h>
#include <priel.h>

#include "demo-app-scroller.h"
#include "demo-haptics.h"
#include "demo-large-title.h"
#include "demo-swipe-registry.h"

enum {
  PAGE_ALARMS,
  PAGE_WORLD,
  PAGE_TIMER,
  PAGE_STOPWATCH,
  N_PAGES,
};

typedef enum {
  RUN_IDLE,
  RUN_RUNNING,
  RUN_PAUSED,
} RunState;

typedef struct
{
  guint    id;
  int      hour, minute;
  gboolean enabled;
  char    *label;
} Alarm;

typedef struct
{
  Alarm *alarm;
  guint  position;
} Deleted;

typedef struct
{
  const char *city;
  GTimeZone  *tz;
  GtkWidget  *row;
  GtkWidget  *time;
} City;

struct _DemoClock
{
  AdwNavigationPage parent_instance;

  gboolean mouse_drag;

  AdwToastOverlay *overlay;
  AdwBottomSheet  *sheet;
  AdwViewStack    *stack;
  GtkWidget       *pager;
  GtkWidget       *add_button;
  GtkWidget       *header;
  GtkWidget       *window_title;
  DemoLargeTitle  *large_title;

  GtkWidget *bins[N_PAGES];
  GtkWidget *scrollers[N_PAGES];
  GtkWidget *contents[N_PAGES];

  GPtrArray *alarms;
  GArray    *deleted;
  AdwToast  *undo_toast;
  guint      next_id;
  GtkWidget *alarm_box;
  GtkWidget *alarm_picker, *label_row;

  GArray *cities;
  guint   world_timeout;

  RunState   timer_state;
  gint64     timer_total, timer_left, timer_deadline;
  double     timer_fraction;
  GtkWidget *timer_ring, *timer_stack, *timer_digits, *timer_start, *timer_reset;
  GtkWidget *timer_picker;

  RunState   sw_state;
  gint64     sw_acc, sw_start, sw_last_lap;
  double     sw_fraction;
  guint      sw_laps;
  GtkWidget *sw_ring, *sw_digits, *sw_start_button, *sw_left, *sw_lap_list;
};

G_DEFINE_FINAL_TYPE (DemoClock, demo_clock, ADW_TYPE_NAVIGATION_PAGE)

static void
toast (DemoClock  *self,
       const char *text)
{
  adw_toast_overlay_add_toast (self->overlay, adw_toast_new (text));
}

/* ---- the progress ring: the accent colour on a dim track, driven by the frame clock ---- */

static void
ring_draw (GtkDrawingArea *area,
           cairo_t        *cr,
           int             width,
           int             height,
           gpointer        data)
{
  double   fraction = *(double *) data;
  double   line = 8, radius = MIN (width, height) / 2.0 - line;
  GdkRGBA  fg;
  GdkRGBA *accent = adw_style_manager_get_accent_color_rgba (adw_style_manager_get_default ());

  gtk_widget_get_color (GTK_WIDGET (area), &fg);
  cairo_set_line_width (cr, line);
  cairo_set_line_cap (cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_source_rgba (cr, fg.red, fg.green, fg.blue, 0.15);
  cairo_arc (cr, width / 2.0, height / 2.0, radius, 0, 2 * G_PI);
  cairo_stroke (cr);
  if (fraction > 0.0005) {
    cairo_set_source_rgba (cr, accent->red, accent->green, accent->blue, 1);
    cairo_arc (cr, width / 2.0, height / 2.0, radius, -G_PI / 2, -G_PI / 2 + 2 * G_PI * CLAMP (fraction, 0, 1));
    cairo_stroke (cr);
  }
  gdk_rgba_free (accent);
}

static GtkWidget *
ring_new (double *fraction)
{
  GtkWidget *area = gtk_drawing_area_new ();

  gtk_drawing_area_set_content_width (GTK_DRAWING_AREA (area), 280);
  gtk_drawing_area_set_content_height (GTK_DRAWING_AREA (area), 280);
  gtk_drawing_area_set_draw_func (GTK_DRAWING_AREA (area), ring_draw, fraction, NULL);
  gtk_widget_set_halign (area, GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (area, "clock-ring");

  return area;
}

/* A time as the numerals show it. */
static char *
format_time (gint64   us,
             gboolean hours,
             gboolean centis)
{
  gint64 cs = us / 10000;
  int    h = (int) (cs / 360000), m = (int) (cs / 6000 % 60), s = (int) (cs / 100 % 60), c = (int) (cs % 100);

  if (hours && centis)
    return g_strdup_printf ("%d:%02d:%02d.%02d", h, m, s, c);
  if (hours)
    return g_strdup_printf ("%d:%02d:%02d", h, m, s);
  if (centis)
    return g_strdup_printf ("%02d:%02d.%02d", h * 60 + m, s, c);
  return g_strdup_printf ("%02d:%02d", h * 60 + m, s);
}

/* ---- the alarms ---- */

static void
alarm_free (gpointer data)
{
  Alarm *alarm = data;

  g_free (alarm->label);
  g_free (alarm);
}

static void
deleted_clear (gpointer data)
{
  Alarm *alarm = ((Deleted *) data)->alarm;

  if (alarm)
    alarm_free (alarm);
}

static Alarm *
alarm_new (DemoClock  *self,
           int         hour,
           int         minute,
           gboolean    enabled,
           const char *label)
{
  Alarm *alarm = g_new0 (Alarm, 1);

  alarm->id = ++self->next_id;
  alarm->hour = hour;
  alarm->minute = minute;
  alarm->enabled = enabled;
  alarm->label = g_strdup (label);

  return alarm;
}

static char *
alarm_in_text (int hour,
               int minute)
{
  g_autoptr (GDateTime) now = g_date_time_new_now_local ();
  g_autoptr (GDateTime) at = g_date_time_new_local (g_date_time_get_year (now), g_date_time_get_month (now),
                                                    g_date_time_get_day_of_month (now), hour, minute, 0);
  gint64 minutes;

  if (g_date_time_compare (at, now) <= 0) {
    GDateTime *next = g_date_time_add_days (at, 1);

    g_date_time_unref (at);
    at = next;
  }
  minutes = (g_date_time_difference (at, now) + G_TIME_SPAN_MINUTE - 1) / G_TIME_SPAN_MINUTE;
  if (minutes < 60)
    return g_strdup_printf (_ ("Alarm in %d min"), (int) minutes);

  return g_strdup_printf (_ ("Alarm in %d h %d min"), (int) (minutes / 60), (int) (minutes % 60));
}

static void
alarm_toggled_cb (AdwSwitchRow     *row,
                  GParamSpec *pspec G_GNUC_UNUSED,
                  DemoClock        *self)
{
  Alarm           *alarm = g_object_get_data (G_OBJECT (row), "alarm");
  g_autofree char *text = NULL;

  alarm->enabled = adw_switch_row_get_active (row);
  if (alarm->enabled) {
    text = alarm_in_text (alarm->hour, alarm->minute);
    toast (self, text);
  }
}

static GtkWidget *
alarm_card_new (DemoClock *self,
                Alarm     *alarm)
{
  g_autoptr (PrielSwipeAction) end = g_object_new (PRIEL_TYPE_SWIPE_ACTION,
                                                   "title", _ ("_Delete"),
                                                   "icon-name", "user-trash-symbolic",
                                                   "action-name", "clock.delete",
                                                   "role", PRIEL_SWIPE_ROLE_DESTRUCTIVE,
                                                   "dismisses", TRUE, NULL);
  g_autofree char *title = g_markup_printf_escaped ("<span size='xx-large' font_features='tnum'>%02d:%02d</span>",
                                                    alarm->hour, alarm->minute);
  GtkWidget       *list, *row, *swipe;

  priel_swipe_action_set_action_target (end, "u", alarm->id);

  row = adw_switch_row_new ();
  adw_preferences_row_set_use_markup (ADW_PREFERENCES_ROW (row), TRUE);
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  adw_action_row_set_subtitle (ADW_ACTION_ROW (row), alarm->label);
  adw_switch_row_set_active (ADW_SWITCH_ROW (row), alarm->enabled);
  g_object_set_data (G_OBJECT (row), "alarm", alarm);
  g_signal_connect (row, "notify::active", G_CALLBACK (alarm_toggled_cb), self);
  demo_haptics_watch_switch (ADW_SWITCH_ROW (row));

  list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (list, "boxed-list");
  gtk_list_box_append (GTK_LIST_BOX (list), row);

  swipe = g_object_new (PRIEL_TYPE_SWIPE_BIN, "end-action", end, "allow-mouse-drag", self->mouse_drag, NULL);
  demo_swipe_registry_add (swipe);
  priel_swipe_bin_set_child (PRIEL_SWIPE_BIN (swipe), list);
  g_object_set_data (G_OBJECT (swipe), "alarm", alarm);

  return swipe;
}

static void
insert_card (DemoClock *self,
             Alarm     *alarm,
             guint      position)
{
  GtkWidget *sibling = NULL, *card = alarm_card_new (self, alarm);

  for (guint i = 0; i < position; i++)
    sibling = sibling ? gtk_widget_get_next_sibling (sibling) : gtk_widget_get_first_child (self->alarm_box);
  gtk_box_insert_child_after (GTK_BOX (self->alarm_box), card, sibling);
}

static guint
sorted_position (DemoClock *self,
                 Alarm     *alarm)
{
  guint i = 0;

  while (i < self->alarms->len) {
    Alarm *other = g_ptr_array_index (self->alarms, i);

    if (other->hour * 60 + other->minute > alarm->hour * 60 + alarm->minute)
      break;
    i++;
  }

  return i;
}

static void
update_undo_toast (DemoClock *self);

static void
toast_dismissed_cb (AdwToast *toast G_GNUC_UNUSED,
                    DemoClock      *self)
{
  GAction *undo = g_action_map_lookup_action (G_ACTION_MAP (g_object_get_data (G_OBJECT (self), "actions")), "undo");

  self->undo_toast = NULL;
  g_array_set_size (self->deleted, 0);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (undo), FALSE);
}

static void
update_undo_toast (DemoClock *self)
{
  guint            n = self->deleted->len;
  g_autofree char *title = NULL;

  if (n == 1) {
    Alarm *alarm = g_array_index (self->deleted, Deleted, 0).alarm;

    title = g_strdup_printf (_ ("Alarm %02d:%02d deleted"), alarm->hour, alarm->minute);
  } else {
    title = g_strdup_printf (ngettext ("%d alarm deleted", "%d alarms deleted", n), n);
  }

  if (!self->undo_toast) {
    GAction *undo = g_action_map_lookup_action (G_ACTION_MAP (g_object_get_data (G_OBJECT (self), "actions")), "undo");

    self->undo_toast = adw_toast_new (title);
    adw_toast_set_button_label (self->undo_toast, _ ("_Undo"));
    adw_toast_set_action_name (self->undo_toast, "clock.undo");
    adw_toast_set_priority (self->undo_toast, ADW_TOAST_PRIORITY_HIGH);
    g_signal_connect (self->undo_toast, "dismissed", G_CALLBACK (toast_dismissed_cb), self);
    g_simple_action_set_enabled (G_SIMPLE_ACTION (undo), TRUE);
    adw_toast_overlay_add_toast (self->overlay, self->undo_toast);
  } else {
    adw_toast_set_title (self->undo_toast, title);
  }
}

static void
delete_cb (GSimpleAction *action G_GNUC_UNUSED,
           GVariant             *parameter,
           gpointer              data)
{
  DemoClock *self = data;
  guint      id = g_variant_get_uint32 (parameter);

  for (guint i = 0; i < self->alarms->len; i++) {
    Alarm     *alarm = g_ptr_array_index (self->alarms, i);
    Deleted    deleted;
    GtkWidget *card = gtk_widget_get_first_child (self->alarm_box);

    if (alarm->id != id)
      continue;
    for (guint k = 0; k < i; k++)
      card = gtk_widget_get_next_sibling (card);
    deleted.alarm = alarm;
    deleted.position = i;
    g_ptr_array_steal_index (self->alarms, i);
    g_array_append_val (self->deleted, deleted);
    gtk_box_remove (GTK_BOX (self->alarm_box), card);
    update_undo_toast (self);
    return;
  }
}

static void
undo_cb (GSimpleAction *action G_GNUC_UNUSED,
         GVariant *parameter   G_GNUC_UNUSED,
         gpointer              data)
{
  DemoClock *self = data;
  AdwToast  *undo_toast = self->undo_toast;

  if (!undo_toast)
    return;
  for (guint i = self->deleted->len; i > 0; i--) {
    Deleted *deleted = &g_array_index (self->deleted, Deleted, i - 1);
    guint    position = MIN (deleted->position, self->alarms->len);

    g_ptr_array_insert (self->alarms, position, deleted->alarm);
    insert_card (self, deleted->alarm, position);
    deleted->alarm = NULL;
  }
  g_array_set_size (self->deleted, 0);
  adw_toast_dismiss (undo_toast);
}

/* ---- the sheet that adds an alarm ---- */

static void
add_cb (GSimpleAction *action G_GNUC_UNUSED,
        GVariant *parameter   G_GNUC_UNUSED,
        gpointer              data)
{
  DemoClock *self = data;
  g_autoptr (GDateTime) now = g_date_time_new_now_local ();

  priel_time_picker_set_seconds (PRIEL_TIME_PICKER (self->alarm_picker), (g_date_time_get_hour (now) + 1) % 24 * 3600);
  gtk_editable_set_text (GTK_EDITABLE (self->label_row), "");
  adw_bottom_sheet_set_open (self->sheet, TRUE);
}

static void
add_confirm_cb (GSimpleAction *action G_GNUC_UNUSED,
                GVariant *parameter   G_GNUC_UNUSED,
                gpointer              data)
{
  DemoClock       *self = data;
  const char      *label = gtk_editable_get_text (GTK_EDITABLE (self->label_row));
  int              seconds = priel_time_picker_get_seconds (PRIEL_TIME_PICKER (self->alarm_picker));
  Alarm           *alarm = alarm_new (self, seconds / 3600, seconds / 60 % 60, TRUE, *label ? label : _ ("Alarm"));
  guint            position = sorted_position (self, alarm);
  g_autofree char *text = alarm_in_text (alarm->hour, alarm->minute);

  g_ptr_array_insert (self->alarms, position, alarm);
  insert_card (self, alarm, position);
  adw_bottom_sheet_set_open (self->sheet, FALSE);
  toast (self, text);
}

static GtkWidget *
sheet_new (DemoClock *self)
{
  GtkWidget *box, *title, *button, *scroller;

  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 18);
  gtk_widget_set_margin_top (box, 24);
  gtk_widget_set_margin_bottom (box, 24);
  gtk_widget_set_margin_start (box, 18);
  gtk_widget_set_margin_end (box, 18);

  title = gtk_label_new (_ ("New Alarm"));
  gtk_widget_add_css_class (title, "title-2");
  gtk_box_append (GTK_BOX (box), title);

  self->alarm_picker = priel_time_picker_new ();
  priel_time_picker_set_seconds (PRIEL_TIME_PICKER (self->alarm_picker), 7 * 3600);
  gtk_box_append (GTK_BOX (box), self->alarm_picker);

  {
    GtkWidget *list = gtk_list_box_new ();

    self->label_row = adw_entry_row_new ();
    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (self->label_row), _ ("Name"));
    gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class (list, "boxed-list");
    gtk_list_box_append (GTK_LIST_BOX (list), self->label_row);
    gtk_box_append (GTK_BOX (box), list);
  }

  button = gtk_button_new_with_mnemonic (_ ("_Add Alarm"));
  gtk_actionable_set_action_name (GTK_ACTIONABLE (button), "clock.add-confirm");
  gtk_widget_add_css_class (button, "suggested-action");
  gtk_widget_add_css_class (button, "pill");
  gtk_widget_set_halign (button, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (box), button);

  /* The bottom sheet counts the sheet's minimum height even while it is closed: unscrolled, the
   * pickers made the whole page 399 px high, taller than a phone in landscape. */
  scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), box);

  return scroller;
}

static GtkWidget *
alarms_page_new (DemoClock *self)
{
  static const struct
  {
    int         hour, minute;
    gboolean    enabled;
    const char *label;
  } initial[] = {
    { 6, 45, TRUE, N_ ("Work") },
    { 7, 30, FALSE, N_ ("Weekend") },
    { 22, 0, TRUE, N_ ("Bedtime") },
  };
  GtkWidget *clamp;

  self->alarm_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  for (guint i = 0; i < G_N_ELEMENTS (initial); i++) {
    Alarm *alarm = alarm_new (self, initial[i].hour, initial[i].minute, initial[i].enabled, _ (initial[i].label));

    g_ptr_array_add (self->alarms, alarm);
    insert_card (self, alarm, i);
  }
  clamp = adw_clamp_new ();
  adw_clamp_set_maximum_size (ADW_CLAMP (clamp), 600);
  adw_clamp_set_child (ADW_CLAMP (clamp), self->alarm_box);
  gtk_widget_set_valign (clamp, GTK_ALIGN_START);
  gtk_widget_set_margin_top (clamp, 12);
  gtk_widget_set_margin_bottom (clamp, 12);
  gtk_widget_set_margin_start (clamp, 12);
  gtk_widget_set_margin_end (clamp, 12);

  return g_object_ref_sink (clamp);
}

/* ---- the world clocks ---- */

static void
update_world (DemoClock *self)
{
  g_autoptr (GTimeZone) local = g_time_zone_new_local ();
  g_autoptr (GDateTime) here = g_date_time_new_now (local);

  for (guint i = 0; i < self->cities->len; i++) {
    City *city = &g_array_index (self->cities, City, i);
    g_autoptr (GDateTime) there = g_date_time_to_timezone (here, city->tz);
    g_autofree char *time = g_date_time_format (there, "%H:%M");
    g_autofree char *subtitle = NULL;
    int              minutes = (int) ((g_time_zone_get_offset (city->tz, g_time_zone_find_interval (city->tz, G_TIME_TYPE_UNIVERSAL, g_date_time_to_unix (here))) -
                                       g_time_zone_get_offset (local, g_time_zone_find_interval (local, G_TIME_TYPE_UNIVERSAL, g_date_time_to_unix (here)))) /
                                      60);
    int              days = g_date_time_get_day_of_year (there) - g_date_time_get_day_of_year (here);
    const char      *day = _ ("Today");

    if (days != 0 && g_date_time_get_year (there) != g_date_time_get_year (here))
      days = g_date_time_get_year (there) > g_date_time_get_year (here) ? 1 : -1;
    if (days > 0)
      day = _ ("Tomorrow");
    else if (days < 0)
      day = _ ("Yesterday");
    if (minutes == 0)
      subtitle = g_strdup_printf (_ ("%s, same time"), day);
    else
      subtitle = g_strdup_printf ("%s, %c%d:%02d h", day, minutes < 0 ? '-' : '+', abs (minutes) / 60, abs (minutes) % 60);

    gtk_label_set_text (GTK_LABEL (city->time), time);
    adw_action_row_set_subtitle (ADW_ACTION_ROW (city->row), subtitle);
  }
}

static gboolean
world_tick_cb (gpointer data)
{
  update_world (data);

  return G_SOURCE_CONTINUE;
}

static GtkWidget *
world_page_new (DemoClock *self)
{
  static const struct
  {
    const char *name, *id;
  } zones[] = {
    { N_ ("Local time"), NULL },
    { N_ ("Leeuwarden"), "Europe/Amsterdam" },
    { N_ ("Reykjavik"), "Atlantic/Reykjavik" },
    { N_ ("New York"), "America/New_York" },
    { N_ ("Los Angeles"), "America/Los_Angeles" },
    { N_ ("Mumbai"), "Asia/Kolkata" },
    { N_ ("Tokyo"), "Asia/Tokyo" },
    { N_ ("Sydney"), "Australia/Sydney" },
  };
  GtkWidget *list, *clamp;

  self->cities = g_array_new (FALSE, TRUE, sizeof (City));
  list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (list, "boxed-list");
  for (guint i = 0; i < G_N_ELEMENTS (zones); i++) {
    City city = { 0 };

    city.city = zones[i].name;
    city.tz = zones[i].id ? g_time_zone_new_identifier (zones[i].id) : g_time_zone_new_local ();
    if (!city.tz)
      city.tz = g_time_zone_new_utc ();
    city.row = adw_action_row_new ();
    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (city.row), _ (zones[i].name));
    city.time = gtk_label_new ("");
    gtk_widget_add_css_class (city.time, "title-2");
    gtk_widget_add_css_class (city.time, "numeric");
    adw_action_row_add_suffix (ADW_ACTION_ROW (city.row), city.time);
    gtk_list_box_append (GTK_LIST_BOX (list), city.row);
    g_array_append_val (self->cities, city);
  }
  update_world (self);
  self->world_timeout = g_timeout_add_seconds (1, world_tick_cb, self);

  clamp = adw_clamp_new ();
  adw_clamp_set_maximum_size (ADW_CLAMP (clamp), 600);
  adw_clamp_set_child (ADW_CLAMP (clamp), list);
  gtk_widget_set_valign (clamp, GTK_ALIGN_START);
  gtk_widget_set_margin_top (clamp, 12);
  gtk_widget_set_margin_bottom (clamp, 12);
  gtk_widget_set_margin_start (clamp, 12);
  gtk_widget_set_margin_end (clamp, 12);

  return g_object_ref_sink (clamp);
}

/* ---- the timer ---- */

static gboolean
timer_tick_cb (GtkWidget *widget    G_GNUC_UNUSED,
               GdkFrameClock *clock G_GNUC_UNUSED,
               gpointer             data)
{
  DemoClock       *self = data;
  gint64           left = self->timer_deadline - g_get_monotonic_time ();
  g_autofree char *text = NULL;

  if (left <= 0) {
    self->timer_state = RUN_IDLE;
    self->timer_fraction = 1;
    gtk_stack_set_visible_child_name (GTK_STACK (self->timer_stack), "set");
    gtk_widget_set_visible (self->timer_reset, FALSE);
    gtk_button_set_label (GTK_BUTTON (self->timer_start), _ ("Start"));
    gtk_widget_queue_draw (self->timer_ring);
    toast (self, _ ("Timer finished"));

    return G_SOURCE_REMOVE;
  }
  self->timer_left = left;
  self->timer_fraction = (double) left / self->timer_total;
  text = format_time (left + 999999, self->timer_total >= 3600 * G_TIME_SPAN_SECOND, FALSE);
  gtk_label_set_text (GTK_LABEL (self->timer_digits), text);
  gtk_widget_queue_draw (self->timer_ring);

  return G_SOURCE_CONTINUE;
}

static void
timer_start_cb (DemoClock *self)
{
  if (self->timer_state == RUN_RUNNING) {
    self->timer_state = RUN_PAUSED;
    self->timer_left = self->timer_deadline - g_get_monotonic_time ();
    gtk_button_set_label (GTK_BUTTON (self->timer_start), _ ("Resume"));
    return;
  }
  if (self->timer_state == RUN_IDLE) {
    self->timer_total = priel_time_picker_get_seconds (PRIEL_TIME_PICKER (self->timer_picker)) * G_TIME_SPAN_SECOND;
    if (self->timer_total == 0) {
      toast (self, _ ("Set a time first"));
      return;
    }
    self->timer_left = self->timer_total;
  }
  self->timer_state = RUN_RUNNING;
  self->timer_deadline = g_get_monotonic_time () + self->timer_left;
  gtk_stack_set_visible_child_name (GTK_STACK (self->timer_stack), "run");
  gtk_widget_set_visible (self->timer_reset, TRUE);
  gtk_button_set_label (GTK_BUTTON (self->timer_start), _ ("Pause"));
  gtk_widget_add_tick_callback (self->timer_ring, timer_tick_cb, self, NULL);
}

static void
timer_reset_cb (DemoClock *self)
{
  self->timer_state = RUN_IDLE;
  self->timer_fraction = 1;
  gtk_stack_set_visible_child_name (GTK_STACK (self->timer_stack), "set");
  gtk_widget_set_visible (self->timer_reset, FALSE);
  gtk_button_set_label (GTK_BUTTON (self->timer_start), _ ("Start"));
  gtk_widget_queue_draw (self->timer_ring);
}

static GtkWidget *
pill_button (const char *label,
             const char *css)
{
  GtkWidget *button = gtk_button_new_with_label (label);

  gtk_widget_add_css_class (button, "pill");
  if (css)
    gtk_widget_add_css_class (button, css);

  return button;
}

static GtkWidget *
timer_page_new (DemoClock *self)
{
  GtkWidget *box, *overlay, *buttons;

  self->timer_fraction = 1;
  self->timer_ring = ring_new (&self->timer_fraction);
  self->timer_stack = gtk_stack_new ();
  gtk_stack_set_transition_type (GTK_STACK (self->timer_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
  gtk_widget_set_halign (self->timer_stack, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (self->timer_stack, GTK_ALIGN_CENTER);

  self->timer_picker = priel_time_picker_new ();
  priel_time_picker_set_mode (PRIEL_TIME_PICKER (self->timer_picker), PRIEL_TIME_PICKER_MODE_DURATION);
  priel_time_picker_set_show_seconds (PRIEL_TIME_PICKER (self->timer_picker), TRUE);
  priel_time_picker_set_seconds (PRIEL_TIME_PICKER (self->timer_picker), 5 * 60);
  gtk_stack_add_named (GTK_STACK (self->timer_stack), self->timer_picker, "set");
  self->timer_digits = gtk_label_new ("05:00");
  gtk_widget_add_css_class (self->timer_digits, "clock-digits");
  gtk_widget_add_css_class (self->timer_digits, "numeric");
  gtk_widget_set_halign (self->timer_digits, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (self->timer_digits, GTK_ALIGN_CENTER);

  overlay = gtk_overlay_new ();
  gtk_widget_set_halign (overlay, GTK_ALIGN_CENTER);
  gtk_overlay_set_child (GTK_OVERLAY (overlay), self->timer_ring);
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), self->timer_digits);
  gtk_stack_add_named (GTK_STACK (self->timer_stack), overlay, "run");

  self->timer_reset = pill_button (_ ("Reset"), NULL);
  gtk_widget_set_visible (self->timer_reset, FALSE);
  g_signal_connect_swapped (self->timer_reset, "clicked", G_CALLBACK (timer_reset_cb), self);
  self->timer_start = pill_button (_ ("Start"), "suggested-action");
  g_signal_connect_swapped (self->timer_start, "clicked", G_CALLBACK (timer_start_cb), self);
  buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_halign (buttons, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (buttons), self->timer_reset);
  gtk_box_append (GTK_BOX (buttons), self->timer_start);

  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 24);
  gtk_widget_set_margin_top (box, 24);
  gtk_widget_set_margin_bottom (box, 24);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);
  gtk_box_append (GTK_BOX (box), self->timer_stack);
  gtk_box_append (GTK_BOX (box), buttons);

  return g_object_ref_sink (box);
}

/* ---- the stopwatch ---- */

static gint64
sw_elapsed (DemoClock *self)
{
  return self->sw_acc + (self->sw_state == RUN_RUNNING ? g_get_monotonic_time () - self->sw_start : 0);
}

static void
sw_update (DemoClock *self)
{
  gint64           elapsed = sw_elapsed (self);
  g_autofree char *text = format_time (elapsed, elapsed >= 3600 * G_TIME_SPAN_SECOND, TRUE);

  gtk_label_set_text (GTK_LABEL (self->sw_digits), text);
  self->sw_fraction = fmod ((double) elapsed, 60.0 * G_TIME_SPAN_SECOND) / (60.0 * G_TIME_SPAN_SECOND);
  gtk_widget_queue_draw (self->sw_ring);
}

static gboolean
sw_tick_cb (GtkWidget *widget    G_GNUC_UNUSED,
            GdkFrameClock *clock G_GNUC_UNUSED,
            gpointer             data)
{
  DemoClock *self = data;

  sw_update (self);

  return self->sw_state == RUN_RUNNING ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

static void
sw_buttons_update (DemoClock *self)
{
  gtk_button_set_label (GTK_BUTTON (self->sw_start_button), self->sw_state == RUN_RUNNING ? _ ("Pause") : self->sw_state == RUN_PAUSED ? _ ("Resume")
                                                                                                                                       : _ ("Start"));
  gtk_widget_set_visible (self->sw_left, self->sw_state != RUN_IDLE);
  gtk_button_set_label (GTK_BUTTON (self->sw_left), self->sw_state == RUN_RUNNING ? _ ("Lap") : _ ("Reset"));
}

static void
sw_start_cb (DemoClock *self)
{
  if (self->sw_state == RUN_RUNNING) {
    self->sw_acc = sw_elapsed (self);
    self->sw_state = RUN_PAUSED;
  } else {
    self->sw_state = RUN_RUNNING;
    self->sw_start = g_get_monotonic_time ();
    gtk_widget_add_tick_callback (self->sw_ring, sw_tick_cb, self, NULL);
  }
  sw_buttons_update (self);
}

static void
sw_left_cb (DemoClock *self)
{
  if (self->sw_state == RUN_RUNNING) {
    gint64           elapsed = sw_elapsed (self);
    g_autofree char *total = format_time (elapsed, elapsed >= 3600 * G_TIME_SPAN_SECOND, TRUE);
    g_autofree char *delta_text = format_time (elapsed - self->sw_last_lap, FALSE, TRUE);
    g_autofree char *title = g_strdup_printf (_ ("Lap %u"), ++self->sw_laps);
    g_autofree char *delta = g_strdup_printf ("+%s", delta_text);
    GtkWidget       *row = adw_action_row_new (), *label = gtk_label_new (total);

    self->sw_last_lap = elapsed;
    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
    adw_action_row_set_subtitle (ADW_ACTION_ROW (row), delta);
    gtk_widget_add_css_class (row, "numeric");
    gtk_widget_add_css_class (label, "numeric");
    adw_action_row_add_suffix (ADW_ACTION_ROW (row), label);
    gtk_list_box_prepend (GTK_LIST_BOX (self->sw_lap_list), row);
    gtk_widget_set_visible (self->sw_lap_list, TRUE);
    return;
  }
  self->sw_state = RUN_IDLE;
  self->sw_acc = 0;
  self->sw_last_lap = 0;
  self->sw_laps = 0;
  gtk_list_box_remove_all (GTK_LIST_BOX (self->sw_lap_list));
  gtk_widget_set_visible (self->sw_lap_list, FALSE);
  sw_update (self);
  sw_buttons_update (self);
}

static GtkWidget *
stopwatch_page_new (DemoClock *self)
{
  GtkWidget *box, *overlay, *buttons, *clamp;

  self->sw_ring = ring_new (&self->sw_fraction);
  self->sw_digits = gtk_label_new ("00:00.00");
  gtk_widget_add_css_class (self->sw_digits, "clock-digits");
  gtk_widget_add_css_class (self->sw_digits, "numeric");
  gtk_widget_set_halign (self->sw_digits, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (self->sw_digits, GTK_ALIGN_CENTER);
  overlay = gtk_overlay_new ();
  gtk_widget_set_halign (overlay, GTK_ALIGN_CENTER);
  gtk_overlay_set_child (GTK_OVERLAY (overlay), self->sw_ring);
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), self->sw_digits);

  self->sw_left = pill_button (_ ("Reset"), NULL);
  gtk_widget_set_visible (self->sw_left, FALSE);
  g_signal_connect_swapped (self->sw_left, "clicked", G_CALLBACK (sw_left_cb), self);
  self->sw_start_button = pill_button (_ ("Start"), "suggested-action");
  g_signal_connect_swapped (self->sw_start_button, "clicked", G_CALLBACK (sw_start_cb), self);
  buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_halign (buttons, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (buttons), self->sw_left);
  gtk_box_append (GTK_BOX (buttons), self->sw_start_button);

  self->sw_lap_list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (self->sw_lap_list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (self->sw_lap_list, "boxed-list");
  gtk_widget_set_visible (self->sw_lap_list, FALSE);
  clamp = adw_clamp_new ();
  adw_clamp_set_maximum_size (ADW_CLAMP (clamp), 600);
  adw_clamp_set_child (ADW_CLAMP (clamp), self->sw_lap_list);
  gtk_widget_set_margin_start (clamp, 12);
  gtk_widget_set_margin_end (clamp, 12);

  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 24);
  gtk_widget_set_margin_top (box, 24);
  gtk_widget_set_margin_bottom (box, 24);
  gtk_box_append (GTK_BOX (box), overlay);
  gtk_box_append (GTK_BOX (box), buttons);
  gtk_box_append (GTK_BOX (box), clamp);

  return g_object_ref_sink (box);
}

/* ---- the pages ---- */

/* No large title here: the page names are the switcher's, so a title over them would say "Clock" four
 * times. The tap on the header still scrolls the page that shows, so the tracker only follows it. */
static void
tap_target_update (DemoClock *self)
{
  GtkWidget *visible = adw_view_stack_get_visible_child (self->stack);

  for (guint i = 0; i < N_PAGES; i++)
    if (self->scrollers[i] && self->bins[i] == visible)
      demo_large_title_set_scroller (self->large_title, self->scrollers[i]);
}

static void
build_pages (DemoClock *self)
{
  for (guint i = 0; i < N_PAGES; i++) {
    if (self->scrollers[i]) {
      demo_app_scroller_set_child (self->scrollers[i], NULL);
      g_clear_object (&self->scrollers[i]);
    }
    adw_bin_set_child (ADW_BIN (self->bins[i]), NULL);
  }
  for (guint i = 0; i < N_PAGES; i++) {
    self->scrollers[i] = demo_app_scroller_new (self->mouse_drag);
    demo_app_scroller_set_child (self->scrollers[i], self->contents[i]);
    adw_bin_set_child (ADW_BIN (self->bins[i]), self->scrollers[i]);
  }
  tap_target_update (self);
  for (GtkWidget *card = gtk_widget_get_first_child (self->alarm_box); card; card = gtk_widget_get_next_sibling (card))
    priel_swipe_bin_set_allow_mouse_drag (PRIEL_SWIPE_BIN (card), self->mouse_drag);
}

void
demo_clock_set_mouse_drag (DemoClock *self,
                           gboolean   mouse_drag)
{
  if (self->scrollers[0] && self->mouse_drag == mouse_drag)
    return;
  self->mouse_drag = mouse_drag;
  priel_view_pager_set_allow_mouse_drag (PRIEL_VIEW_PAGER (self->pager), mouse_drag);
  build_pages (self);
}

static void
visible_page_changed_cb (DemoClock *self)
{
  tap_target_update (self);
  gtk_widget_set_visible (self->add_button,
                          g_strcmp0 (adw_view_stack_get_visible_child_name (self->stack), "alarms") == 0);
}

static void
demo_clock_init (DemoClock *self)
{
  static const GActionEntry entries[] = {
    { .name = "undo", .activate = undo_cb },
    { .name = "delete", .parameter_type = "u", .activate = delete_cb },
    { .name = "add", .activate = add_cb },
    { .name = "add-confirm", .activate = add_confirm_cb },
  };
  static const struct
  {
    const char *name, *title, *icon;
  } pages[N_PAGES] = {
    { "alarms", N_ ("Alarms"), "alarm-symbolic" },
    { "world", N_ ("World"), "find-location-symbolic" },
    { "timer", N_ ("Timer"), "preferences-system-time-symbolic" },
    { "stopwatch", N_ ("Stopwatch"), "org.gnome.clocks-symbolic" },
  };
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  GtkWidget *toolbar, *header, *bottom, *switcher_bin, *sheet;

  self->alarms = g_ptr_array_new_with_free_func (alarm_free);
  self->deleted = g_array_new (FALSE, TRUE, sizeof (Deleted));
  g_array_set_clear_func (self->deleted, deleted_clear);
  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), self);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (group), "undo")), FALSE);
  gtk_widget_insert_action_group (GTK_WIDGET (self), "clock", G_ACTION_GROUP (group));
  g_object_set_data_full (G_OBJECT (self), "actions", g_object_ref (group), g_object_unref);

  adw_navigation_page_set_title (ADW_NAVIGATION_PAGE (self), _ ("Clock"));
  adw_navigation_page_set_tag (ADW_NAVIGATION_PAGE (self), "clock");

  self->contents[PAGE_ALARMS] = alarms_page_new (self);
  self->contents[PAGE_WORLD] = world_page_new (self);
  self->contents[PAGE_TIMER] = timer_page_new (self);
  self->contents[PAGE_STOPWATCH] = stopwatch_page_new (self);

  self->stack = ADW_VIEW_STACK (adw_view_stack_new ());
  for (guint i = 0; i < N_PAGES; i++) {
    self->bins[i] = adw_bin_new ();
    adw_view_stack_add_titled_with_icon (self->stack, self->bins[i], pages[i].name, _ (pages[i].title), pages[i].icon);
  }
  self->pager = priel_view_pager_new ();
  priel_view_pager_set_stack (PRIEL_VIEW_PAGER (self->pager), self->stack);
  gtk_widget_set_vexpand (self->pager, TRUE);

  header = adw_header_bar_new ();
  self->window_title = adw_window_title_new (_ ("Clock"), "");
  adw_header_bar_set_title_widget (ADW_HEADER_BAR (header), self->window_title);
  self->header = header;
  self->large_title = demo_large_title_new (self->window_title);
  demo_large_title_set_enabled (self->large_title, FALSE);
  demo_large_title_attach_header (self->large_title, header);
  self->add_button = gtk_button_new_from_icon_name ("list-add-symbolic");
  gtk_widget_set_tooltip_text (self->add_button, _ ("New Alarm"));
  gtk_actionable_set_action_name (GTK_ACTIONABLE (self->add_button), "clock.add");
  adw_header_bar_pack_start (ADW_HEADER_BAR (header), self->add_button);
  g_signal_connect_swapped (self->stack, "notify::visible-child", G_CALLBACK (visible_page_changed_cb), self);

  bottom = adw_view_switcher_bar_new ();
  adw_view_switcher_bar_set_stack (ADW_VIEW_SWITCHER_BAR (bottom), self->stack);
  adw_view_switcher_bar_set_reveal (ADW_VIEW_SWITCHER_BAR (bottom), TRUE);
  switcher_bin = priel_view_switcher_bin_new ();
  priel_view_switcher_bin_set_child (PRIEL_VIEW_SWITCHER_BIN (switcher_bin), bottom);
  priel_view_switcher_bin_set_pager (PRIEL_VIEW_SWITCHER_BIN (switcher_bin), PRIEL_VIEW_PAGER (self->pager));

  self->overlay = ADW_TOAST_OVERLAY (adw_toast_overlay_new ());
  adw_toast_overlay_set_child (self->overlay, self->pager);

  sheet = adw_bottom_sheet_new ();
  self->sheet = ADW_BOTTOM_SHEET (sheet);
  adw_bottom_sheet_set_content (self->sheet, GTK_WIDGET (self->overlay));
  adw_bottom_sheet_set_sheet (self->sheet, sheet_new (self));
  adw_bottom_sheet_set_show_drag_handle (self->sheet, TRUE);

  toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);
  adw_toolbar_view_add_bottom_bar (ADW_TOOLBAR_VIEW (toolbar), switcher_bin);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), sheet);
  adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), toolbar);

  demo_clock_set_mouse_drag (self, FALSE);
}

static void
demo_clock_dispose (GObject *object)
{
  DemoClock *self = DEMO_CLOCK (object);

  g_clear_handle_id (&self->world_timeout, g_source_remove);
  self->large_title = NULL;
  for (guint i = 0; i < N_PAGES; i++) {
    if (self->scrollers[i])
      demo_app_scroller_set_child (self->scrollers[i], NULL);
    g_clear_object (&self->scrollers[i]);
    g_clear_object (&self->contents[i]);
  }
  if (self->cities) {
    for (guint i = 0; i < self->cities->len; i++)
      g_time_zone_unref (g_array_index (self->cities, City, i).tz);
    g_clear_pointer (&self->cities, g_array_unref);
  }
  g_clear_pointer (&self->deleted, g_array_unref);
  g_clear_pointer (&self->alarms, g_ptr_array_unref);

  G_OBJECT_CLASS (demo_clock_parent_class)->dispose (object);
}

static void
demo_clock_class_init (DemoClockClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = demo_clock_dispose;
}

DemoClock *
demo_clock_new (void)
{
  return g_object_new (DEMO_TYPE_CLOCK, NULL);
}

void
demo_clock_get_parts (DemoClock      *self,
                      DemoClockParts *parts)
{
  parts->pager = self->pager;
  parts->stack = self->stack;
  parts->alarms_scroller = self->scrollers[PAGE_ALARMS];
  parts->alarm_box = self->alarm_box;
  parts->sheet = self->sheet;
  parts->n_alarms = self->alarms->len;
  parts->header = self->header;
  parts->title_widget = self->window_title;
  parts->large_title = self->large_title;
  for (guint i = 0; i < N_PAGES; i++)
    parts->scrollers[i] = self->scrollers[i];
}
