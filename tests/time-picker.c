/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielTimePicker: keys, typing, focus, AM and PM, values from the app, and the geometry of
 * docs/design/time-picker.md. */

#include <adwaita.h>
#include <priel.h>

#include "priel-test-log.h"
#include "priel-time-picker-private.h"

#define AT(h, m, s) ((h) * 3600 + (m) * 60 + (s))

typedef struct
{
  GtkWidget       *window;
  PrielTimePicker *picker;
  PrielTimeColumn *hours, *minutes, *seconds;
  guint            notified;
  int              last;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
notify_cb (PrielTimePicker  *picker,
           GParamSpec *pspec G_GNUC_UNUSED,
           Fixture          *f)
{
  f->notified++;
  f->last = priel_time_picker_get_seconds (picker);
}

static void
fixture_init (Fixture *f)
{
  memset (f, 0, sizeof *f);
  f->window = gtk_window_new ();
  f->picker = PRIEL_TIME_PICKER (priel_time_picker_new ());
  f->hours = priel_time_picker_get_column (f->picker, PRIEL_TIME_HOURS);
  f->minutes = priel_time_picker_get_column (f->picker, PRIEL_TIME_MINUTES);
  f->seconds = priel_time_picker_get_column (f->picker, PRIEL_TIME_SECONDS);
  gtk_window_set_child (GTK_WINDOW (f->window), GTK_WIDGET (f->picker));
  gtk_window_set_default_size (GTK_WINDOW (f->window), 360, 300);
  gtk_window_present (GTK_WINDOW (f->window));
  spin (200);
  g_signal_connect (f->picker, "notify::seconds", G_CALLBACK (notify_cb), f);
}

static void
fixture_clear (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
  spin (50);
}

static int
seconds (Fixture *f)
{
  return priel_time_picker_get_seconds (f->picker);
}

static gboolean
focused (Fixture         *f,
         PrielTimeColumn *column)
{
  return gtk_window_get_focus (GTK_WINDOW (f->window)) == GTK_WIDGET (column);
}

static void
test_keys (void)
{
  Fixture f;

  fixture_init (&f);
  priel_time_picker_set_seconds (f.picker, AT (23, 55, 30));
  g_assert_true (gtk_widget_grab_focus (GTK_WIDGET (f.picker)));
  g_assert_true (focused (&f, f.hours));

  /* A focus that comes by itself opens no keyboard on a phone. */
  g_assert_false (priel_time_column_is_editing (f.hours));

  g_assert_true (priel_time_column_press_key (f.hours, GDK_KEY_Up));
  g_assert_cmpint (seconds (&f), ==, AT (0, 55, 30));
  g_assert_true (priel_time_column_press_key (f.hours, GDK_KEY_Down));
  g_assert_cmpint (seconds (&f), ==, AT (23, 55, 30));
  /* The minutes go round without the hours. */
  g_assert_true (priel_time_column_press_key (f.minutes, GDK_KEY_Page_Up));
  g_assert_cmpint (seconds (&f), ==, AT (23, 5, 30));
  g_assert_true (priel_time_column_press_key (f.minutes, GDK_KEY_End));
  g_assert_cmpint (seconds (&f), ==, AT (23, 59, 30));
  g_assert_true (priel_time_column_press_key (f.minutes, GDK_KEY_Home));
  g_assert_cmpint (seconds (&f), ==, AT (23, 0, 30));

  /* Left and Right walk the numbers and let go at the ends. */
  g_assert_true (priel_time_column_press_key (f.hours, GDK_KEY_Right));
  g_assert_true (focused (&f, f.minutes));
  g_assert_false (priel_time_column_press_key (f.minutes, GDK_KEY_Right));
  g_assert_true (priel_time_column_press_key (f.minutes, GDK_KEY_Left));
  g_assert_true (focused (&f, f.hours));
  g_assert_false (priel_time_column_press_key (f.hours, GDK_KEY_Left));

  /* The dialog's keys are the dialog's. */
  g_assert_false (priel_time_column_press_key (f.hours, GDK_KEY_Return));
  g_assert_false (priel_time_column_press_key (f.hours, GDK_KEY_Escape));
  g_assert_false (priel_time_column_press_key (f.hours, GDK_KEY_Tab));
  fixture_clear (&f);
}

static void
test_typing (void)
{
  Fixture f;

  fixture_init (&f);
  priel_time_picker_set_seconds (f.picker, AT (6, 0, 0));
  gtk_widget_grab_focus (GTK_WIDGET (f.hours));
  f.notified = 0;

  /* The first digit replaces the number, and every digit counts at once. */
  priel_time_column_type (f.hours, "2");
  g_assert_cmpint (f.last, ==, AT (2, 0, 0));
  g_assert_true (focused (&f, f.hours));
  priel_time_column_type (f.hours, "1");
  g_assert_cmpint (f.last, ==, AT (21, 0, 0));
  g_assert_cmpuint (f.notified, ==, 2);
  g_assert_true (focused (&f, f.minutes));
  priel_time_column_type (f.minutes, "45");
  g_assert_cmpint (seconds (&f), ==, AT (21, 45, 0));
  /* The last number keeps the focus, and the next digit starts it anew. */
  g_assert_true (focused (&f, f.minutes));
  priel_time_column_type (f.minutes, "3");
  g_assert_cmpint (seconds (&f), ==, AT (21, 3, 0));
  g_assert_true (priel_time_column_press_key (f.minutes, GDK_KEY_BackSpace));
  g_assert_cmpint (seconds (&f), ==, AT (21, 45, 0));

  /* An hour no second digit can follow, a refused one, and the colon. */
  priel_time_column_type (f.hours, "7");
  g_assert_cmpint (seconds (&f), ==, AT (7, 45, 0));
  g_assert_true (focused (&f, f.minutes));
  gtk_widget_grab_focus (GTK_WIDGET (f.hours));
  priel_time_column_type (f.hours, "29");
  g_assert_cmpint (seconds (&f), ==, AT (2, 45, 0));
  g_assert_true (focused (&f, f.hours));
  priel_time_column_type (f.hours, ":");
  g_assert_true (focused (&f, f.minutes));

  /* A half-typed number is forgotten with the focus: the next digit is a first one. */
  priel_time_column_type (f.minutes, "1");
  gtk_widget_grab_focus (GTK_WIDGET (f.hours));
  gtk_widget_grab_focus (GTK_WIDGET (f.minutes));
  priel_time_column_type (f.minutes, "2");
  g_assert_cmpint (seconds (&f), ==, AT (2, 2, 0));
  fixture_clear (&f);
}

static void
test_duration (void)
{
  Fixture f;

  fixture_init (&f);
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
  priel_time_picker_set_show_seconds (f.picker, TRUE);
  g_assert_true (gtk_widget_get_mapped (GTK_WIDGET (f.seconds)));

  gtk_widget_grab_focus (GTK_WIDGET (f.minutes));
  priel_time_column_type (f.minutes, "90");
  g_assert_cmpint (seconds (&f), ==, AT (1, 30, 0));
  g_assert_cmpint (priel_time_column_get_value (f.hours), ==, 1);
  g_assert_cmpint (priel_time_column_get_value (f.minutes), ==, 30);
  g_assert_true (focused (&f, f.seconds));

  /* 99 hours are the end and not the way round. */
  priel_time_picker_set_seconds (f.picker, AT (99, 0, 0));
  priel_time_column_press_key (f.hours, GDK_KEY_Up);
  g_assert_cmpint (seconds (&f), ==, AT (99, 0, 0));
  gtk_widget_grab_focus (GTK_WIDGET (f.minutes));
  priel_time_column_type (f.minutes, "90");
  g_assert_cmpint (seconds (&f), ==, AT (99, 59, 59));
  g_assert_cmpint (priel_time_column_get_value (f.minutes), ==, 59);
  priel_time_picker_set_seconds (f.picker, G_MAXINT);
  g_assert_cmpint (seconds (&f), ==, AT (99, 59, 59));

  /* The day is shorter. */
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_TIME);
  g_assert_cmpint (f.last, ==, AT (23, 59, 59));
  fixture_clear (&f);
}

/* The order in which an app or a .ui file names the properties does not matter. */
static void
test_long_duration_at_construction (void)
{
  PrielTimePicker *picker = g_object_new (PRIEL_TYPE_TIME_PICKER, "seconds", AT (30, 0, 0), "mode", PRIEL_TIME_PICKER_MODE_DURATION, NULL);

  g_assert_cmpint (priel_time_picker_get_seconds (picker), ==, AT (30, 0, 0));
  g_object_ref_sink (picker);
  g_object_unref (picker);
}

static void
test_twelve_hours (void)
{
  Fixture         f;
  AdwToggleGroup *half;

  fixture_init (&f);
  half = ADW_TOGGLE_GROUP (priel_time_picker_get_half (f.picker));
  g_assert_false (gtk_widget_get_visible (GTK_WIDGET (half)));
  priel_time_picker_set_seconds (f.picker, AT (0, 5, 0));
  f.notified = 0;
  priel_time_picker_set_twelve_hour (f.picker, TRUE);
  g_assert_true (gtk_widget_get_visible (GTK_WIDGET (half)));
  g_assert_cmpint (priel_time_column_get_value (f.hours), ==, 12);
  g_assert_cmpstr (adw_toggle_group_get_active_name (half), ==, "am");
  /* The clock is a matter of the display. */
  g_assert_cmpuint (f.notified, ==, 0);

  adw_toggle_group_set_active_name (half, "pm");
  g_assert_cmpint (f.last, ==, AT (12, 5, 0));
  g_assert_cmpint (priel_time_column_get_value (f.hours), ==, 12);

  /* The first 0 of 09 is no hour yet. */
  gtk_widget_grab_focus (GTK_WIDGET (f.hours));
  priel_time_column_type (f.hours, "0");
  g_assert_cmpint (seconds (&f), ==, AT (12, 5, 0));
  priel_time_column_type (f.hours, "9");
  g_assert_cmpint (seconds (&f), ==, AT (21, 5, 0));

  /* From 11 to 12 the half stays, as on the buttons of a clock. */
  priel_time_picker_set_seconds (f.picker, AT (23, 5, 0));
  priel_time_column_press_key (f.hours, GDK_KEY_Up);
  g_assert_cmpint (seconds (&f), ==, AT (12, 5, 0));

  /* A duration has no halves. */
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
  g_assert_false (gtk_widget_get_visible (GTK_WIDGET (half)));
  g_assert_cmpint (priel_time_column_get_value (f.hours), ==, 12);
  g_assert_cmpint (seconds (&f), ==, AT (12, 5, 0));
  fixture_clear (&f);
}

static void
test_from_the_app (void)
{
  Fixture f;

  fixture_init (&f);
  priel_time_picker_set_seconds (f.picker, AT (12, 48, 20));
  g_assert_cmpuint (f.notified, ==, 1);
  priel_time_picker_set_seconds (f.picker, AT (12, 48, 20));
  g_assert_cmpuint (f.notified, ==, 1);
  priel_time_picker_set_seconds (f.picker, -5);
  g_assert_cmpint (f.last, ==, 0);

  /* The hidden seconds are kept. */
  priel_time_picker_set_seconds (f.picker, AT (12, 48, 20));
  priel_time_column_press_key (f.minutes, GDK_KEY_Up);
  g_assert_cmpint (f.last, ==, AT (12, 49, 20));
  fixture_clear (&f);
}

/* An app may drop the picker from the handler. */
static void
drop_cb (PrielTimePicker  *picker,
         GParamSpec *pspec G_GNUC_UNUSED,
         gpointer          window)
{
  gtk_window_set_child (GTK_WINDOW (window), NULL);
  (void) picker;
}

static void
test_dropped_in_the_handler (void)
{
  const char *texts[] = { "7", "21:3" };

  for (guint i = 0; i < G_N_ELEMENTS (texts); i++) {
    Fixture  f;
    gpointer picker;

    fixture_init (&f);
    gtk_widget_grab_focus (GTK_WIDGET (f.hours));
    picker = f.picker;
    g_object_add_weak_pointer (G_OBJECT (f.picker), &picker);
    g_signal_connect (f.picker, "notify::seconds", G_CALLBACK (drop_cb), f.window);
    priel_time_column_type (f.hours, texts[i]);
    spin (50);
    g_assert_null (picker);
    fixture_clear (&f);
  }
}

static int
size_of (GtkWidget     *widget,
         GtkOrientation orientation,
         gboolean       natural)
{
  int min, nat;

  gtk_widget_measure (widget, orientation, -1, &min, &nat, NULL, NULL);
  return natural ? nat : min;
}

static void
test_geometry (void)
{
  static const struct
  {
    double text;
    int    height;
  } sizes[] = { { 1, 132 }, { 1.5, 158 }, { 2, 184 } };

  for (guint i = 0; i < G_N_ELEMENTS (sizes); i++) {
    for (int halves = 0; halves < 2; halves++) {
      Fixture          f;
      graphene_rect_t  field, arrow, digits;
      graphene_point_t middle;

      g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", (int) (96 * 1024 * sizes[i].text), NULL);
      fixture_init (&f);
      if (halves) {
        priel_time_picker_set_twelve_hour (f.picker, TRUE);
      } else {
        priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
        priel_time_picker_set_show_seconds (f.picker, TRUE);
      }
      gtk_widget_set_size_request (GTK_WIDGET (f.picker), 336, -1);
      gtk_widget_set_halign (GTK_WIDGET (f.picker), GTK_ALIGN_CENTER);
      spin (100);

      /* It fits a phone with a margin of 12 at any text size. */
      g_test_message ("text %.1f: %d x %d", sizes[i].text, size_of (GTK_WIDGET (f.picker), GTK_ORIENTATION_HORIZONTAL, TRUE),
                      size_of (GTK_WIDGET (f.picker), GTK_ORIENTATION_VERTICAL, TRUE));
      g_assert_cmpint (size_of (GTK_WIDGET (f.picker), GTK_ORIENTATION_HORIZONTAL, FALSE), <=, 336);
      g_assert_cmpint (size_of (GTK_WIDGET (f.picker), GTK_ORIENTATION_VERTICAL, FALSE), ==, sizes[i].height);

      /* The arrows stand over the middle of the digits, 6 px from the field. */
      g_assert_true (gtk_widget_compute_bounds (priel_time_picker_get_field (f.picker), GTK_WIDGET (f.picker), &field));
      g_assert_cmpfloat (field.origin.x, >=, 0);
      g_assert_cmpfloat (field.origin.x + field.size.width, <=, gtk_widget_get_width (GTK_WIDGET (f.picker)));
      for (int unit = 0; unit < (halves ? 2 : 3); unit++) {
        GtkWidget *up = priel_time_picker_get_arrow (f.picker, unit, TRUE);
        GtkWidget *column = GTK_WIDGET (priel_time_picker_get_column (f.picker, unit));

        g_assert_true (gtk_widget_compute_bounds (up, GTK_WIDGET (f.picker), &arrow));
        g_assert_cmpfloat (arrow.size.width, ==, 34);
        g_assert_cmpfloat (arrow.origin.y + arrow.size.height + 6, ==, field.origin.y);
        priel_time_column_get_digits (PRIEL_TIME_COLUMN (column), &digits);
        g_assert_true (gtk_widget_compute_point (column, GTK_WIDGET (f.picker),
                                                 &GRAPHENE_POINT_INIT (digits.origin.x + digits.size.width / 2, 0), &middle));
        g_assert_cmpfloat_with_epsilon (arrow.origin.x + 17, middle.x, 1);
      }
      fixture_clear (&f);
    }
  }
  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 96 * 1024, NULL);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/time-picker/keys", test_keys);
  g_test_add_func ("/time-picker/typing", test_typing);
  g_test_add_func ("/time-picker/duration", test_duration);
  g_test_add_func ("/time-picker/long-duration-at-construction", test_long_duration_at_construction);
  g_test_add_func ("/time-picker/twelve-hours", test_twelve_hours);
  g_test_add_func ("/time-picker/from-the-app", test_from_the_app);
  g_test_add_func ("/time-picker/dropped-in-the-handler", test_dropped_in_the_handler);
  g_test_add_func ("/time-picker/geometry", test_geometry);
  return g_test_run ();
}
