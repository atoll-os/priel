/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielTimePicker under a finger, by touches injected through the private compositor (bench/inject):
 * docs/design/time-picker.md, "The roll" and "Motion". */

#include <adwaita.h>
#include <glib/gstdio.h>
#include <math.h>
#include <priel.h>

#include "priel-test-inject.h"
#include "priel-test-log.h"
#include "priel-time-picker-private.h"

#define AT(h, m, s) ((h) * 3600 + (m) * 60 + (s))
/* The height of a number at 100 % text. */
#define ROW 52

typedef struct
{
  GtkWidget       *window;
  GtkWidget       *scroller;
  GtkAdjustment   *vadj;
  PrielTimePicker *picker;
  PrielTimeColumn *watched;
  guint            notified;
  int              last;
  gboolean         moving;
  double           band; /* the furthest the digits were pulled past 99 */
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

/* The private compositor activates no window, so nothing has the global focus. */
static gboolean
focused (Fixture *f)
{
  return gtk_window_get_focus (GTK_WINDOW (f->window)) == GTK_WIDGET (f->watched);
}

static void
notify_cb (PrielTimePicker  *picker,
           GParamSpec *pspec G_GNUC_UNUSED,
           Fixture          *f)
{
  f->notified++;
  f->last = priel_time_picker_get_seconds (picker);
}

static gboolean
watch_cb (gpointer user_data)
{
  Fixture *f = user_data;

  f->moving |= priel_time_column_is_moving (f->watched);
  if (priel_time_column_get_value (f->watched) == 99)
    f->band = MAX (f->band, priel_time_column_get_offset (f->watched));
  return G_SOURCE_CONTINUE;
}

/* The picker in the middle of a page that scrolls, in SCROLLER when there is one. */
static void
fixture_init (Fixture      *f,
              GtkWidget    *scroller,
              PrielTimeUnit unit)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *below = gtk_label_new ("below");

  memset (f, 0, sizeof *f);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE, "gtk-dnd-drag-threshold", 8, NULL);
  f->window = gtk_window_new ();
  f->picker = PRIEL_TIME_PICKER (priel_time_picker_new ());
  f->watched = priel_time_picker_get_column (f->picker, unit);
  gtk_widget_set_margin_top (GTK_WIDGET (f->picker), 300);
  gtk_box_append (GTK_BOX (page), GTK_WIDGET (f->picker));
  gtk_widget_set_size_request (below, -1, 3000);
  gtk_box_append (GTK_BOX (page), below);
  if (!scroller) {
    scroller = gtk_scrolled_window_new ();
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), page);
    f->vadj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scroller));
  } else {
    priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (scroller), page);
    f->vadj = priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (scroller));
  }
  f->scroller = scroller;
  gtk_window_set_child (GTK_WINDOW (f->window), scroller);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && gtk_widget_get_width (GTK_WIDGET (f->picker)) <= 0; i++)
    spin (10);
  spin (300);
  gtk_window_set_focus (GTK_WINDOW (f->window), NULL);
  g_signal_connect (f->picker, "notify::seconds", G_CALLBACK (notify_cb), f);
}

static void
fixture_clear (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
  spin (50);
}

static void
middle_of (Fixture   *f,
           GtkWidget *widget,
           int       *x,
           int       *y)
{
  graphene_rect_t bounds;

  g_assert_true (gtk_widget_compute_bounds (widget, f->window, &bounds));
  *x = (int) (bounds.origin.x + bounds.size.width / 2);
  *y = (int) (bounds.origin.y + bounds.size.height / 2);
}

/* One touch from (X, Y) by DY within MS, held for HOLD ms more. Returns the time after it. */
static int
stroke (GString *samples,
        int      t,
        int      id,
        int      x,
        int      y,
        int      dy,
        int      ms,
        int      hold)
{
  for (int at = 0; at <= ms + hold; at += 8)
    g_string_append_printf (samples, "%d %d %d %d\n", t + at, x, y + (int) (dy * MIN (1.0, (double) at / MAX (1, ms))), id);
  return t + ms + hold;
}

static void
play (Fixture *f,
      GString *samples,
      guint    settle_ms)
{
  char   *path = NULL;
  GError *error = NULL;
  int     fd = g_file_open_tmp ("priel-time-XXXXXX.trace", &path, &error);
  guint   watch = g_timeout_add (2, watch_cb, f);

  g_assert_no_error (error);
  close (fd);
  g_file_set_contents (path, samples->str, (gssize) samples->len, &error);
  g_assert_no_error (error);
  priel_test_inject_trace (path, settle_ms);
  for (int i = 0; i < 400 && priel_time_column_is_moving (f->watched); i++)
    spin (10);
  g_source_remove (watch);
  g_unlink (path);
  g_free (path);
  g_string_free (samples, TRUE);
}

static void
drag (Fixture *f,
      int      dy,
      int      ms,
      int      hold)
{
  GString *samples = g_string_new (NULL);
  int      x, y;

  middle_of (f, GTK_WIDGET (f->watched), &x, &y);
  stroke (samples, 0, 0, x, y, dy, ms, hold);
  play (f, samples, 400);
}

/* Slowly up by three numbers and held, so nothing coasts: they are three more. */
static void
test_follows (void)
{
  Fixture f;

  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  priel_time_picker_set_seconds (f.picker, AT (19, 58, 0));
  f.notified = 0;
  drag (&f, -(3 * ROW + 10), 640, 200);
  /* 58, 59, 0, 1: round, and the hours stay. */
  g_assert_cmpint (f.last, ==, AT (19, 1, 0));
  g_assert_cmpuint (f.notified, ==, 3);
  g_assert_cmpuint (priel_time_column_get_haptic_count (f.watched), ==, 3);
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  /* A roll is no tap: the focus and the keyboard stay away. */
  g_assert_false (focused (&f));

  drag (&f, 2 * ROW + 10, 480, 200);
  g_assert_cmpint (f.last, ==, AT (19, 59, 0));
  /* The page around it did not move. */
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 0);
  fixture_clear (&f);
}

static void
test_flick_rests_on_a_number (void)
{
  Fixture f;
  guint   rows;

  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  drag (&f, -160, 96, 0);
  rows = f.notified;
  g_test_message ("%u numbers", rows);
  g_assert_true (f.moving);
  /* The finger itself passes three. */
  g_assert_cmpuint (rows, >, 4);
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  g_assert_cmpint (f.last, ==, AT (0, rows % 60, 0));
  g_assert_cmpuint (priel_time_column_get_haptic_count (f.watched), ==, rows);
  fixture_clear (&f);
}

/* A second touch stops the roll where it is, and is no tap. */
static void
test_catch (void)
{
  Fixture  f;
  GString *samples = g_string_new (NULL);
  int      x, y, t;
  guint    flicked;

  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  drag (&f, -160, 96, 0);
  flicked = f.notified;
  priel_time_picker_set_seconds (f.picker, 0);
  f.notified = 0;

  middle_of (&f, GTK_WIDGET (f.watched), &x, &y);
  t = stroke (samples, 0, 0, x, y, -160, 96, 0);
  stroke (samples, t + 64, 1, x, y, 0, 0, 80);
  play (&f, samples, 400);
  g_test_message ("%u numbers instead of %u", f.notified, flicked);
  g_assert_cmpuint (f.notified, <, flicked);
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  g_assert_false (focused (&f));
  fixture_clear (&f);
}

static void
test_tap (void)
{
  Fixture f;

  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  drag (&f, 0, 0, 64);
  g_assert_true (focused (&f));
  g_assert_true (priel_time_column_is_editing (f.watched));
  g_assert_cmpuint (f.notified, ==, 0);
  /* A tap starts the typing anew. */
  priel_time_column_type (f.watched, "1");
  drag (&f, 0, 0, 64);
  priel_time_column_type (f.watched, "2");
  g_assert_cmpint (f.last, ==, AT (0, 2, 0));

  /* The phone's keyboard goes along to the next number, and away with the focus. */
  priel_time_column_press_key (f.watched, GDK_KEY_Left);
  g_assert_false (priel_time_column_is_editing (f.watched));
  g_assert_true (priel_time_column_is_editing (priel_time_picker_get_column (f.picker, PRIEL_TIME_HOURS)));
  gtk_window_set_focus (GTK_WINDOW (f.window), NULL);
  g_assert_false (priel_time_column_is_editing (priel_time_picker_get_column (f.picker, PRIEL_TIME_HOURS)));
  fixture_clear (&f);
}

/* 99 hours: the finger pulls a band, and a flick stops at the end. */
static void
test_end (void)
{
  Fixture f;

  fixture_init (&f, NULL, PRIEL_TIME_HOURS);
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
  priel_time_picker_set_seconds (f.picker, AT (98, 0, 0));
  drag (&f, -(4 * ROW), 640, 200);
  g_assert_cmpint (f.last, ==, AT (99, 0, 0));
  /* The finger goes three numbers less the drag threshold too far: 0.55 of 2.85 on a band of one number. */
  g_test_message ("the band: %.3f of a number", f.band);
  g_assert_cmpfloat_with_epsilon (f.band, 0.61, 0.02);
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);

  priel_time_picker_set_seconds (f.picker, AT (97, 0, 0));
  drag (&f, -160, 96, 0);
  g_assert_cmpint (f.last, ==, AT (99, 0, 0));
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  fixture_clear (&f);
}

/* A finger that catches the digits on their way back goes on from where they are. */
static void
test_catch_the_band (void)
{
  Fixture  f;
  GString *samples = g_string_new (NULL);
  int      x, y, t;

  fixture_init (&f, NULL, PRIEL_TIME_HOURS);
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
  priel_time_picker_set_seconds (f.picker, AT (98, 0, 0));
  middle_of (&f, GTK_WIDGET (f.watched), &x, &y);
  t = stroke (samples, 0, 0, x, y, -(4 * ROW), 480, 160);
  stroke (samples, t + 32, 1, x, y, 6 * ROW, 640, 200);
  play (&f, samples, 400);
  g_test_message ("back at %d h", f.last / 3600);
  g_assert_cmpint (f.last, <, AT (97, 0, 0));
  g_assert_cmpint (f.last, >=, AT (93, 0, 0));
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  fixture_clear (&f);
}

/* Digits that large text shrank are under the finger all the same. */
static void
test_follows_scaled (void)
{
  Fixture         f;
  graphene_rect_t digits;

  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 2 * 96 * 1024, NULL);
  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
  priel_time_picker_set_show_seconds (f.picker, TRUE);
  gtk_widget_set_margin_start (GTK_WIDGET (f.picker), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (f.picker), 12);
  spin (200);
  priel_time_column_get_digits (f.watched, &digits);
  g_test_message ("%.1f px a number", digits.size.height);
  drag (&f, -(int) (5.3 * digits.size.height), 960, 200);
  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 96 * 1024, NULL);
  g_assert_cmpint (f.last, ==, AT (0, 5, 0));
  fixture_clear (&f);
}

/* The other scroller, and a drag beside the numbers, which is the page's. */
static void
test_in_a_scroll_view (void)
{
  Fixture  f;
  GString *samples = g_string_new (NULL);
  int      x, y;

  fixture_init (&f, priel_scroll_view_new (), PRIEL_TIME_MINUTES);
  drag (&f, -(3 * ROW + 10), 640, 200);
  g_assert_cmpint (f.last, ==, AT (0, 3, 0));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 0);

  middle_of (&f, GTK_WIDGET (f.picker), &x, &y);
  stroke (samples, 0, 0, 40, y, -120, 480, 200);
  play (&f, samples, 400);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, 60);
  g_assert_cmpint (f.last, ==, AT (0, 3, 0));
  fixture_clear (&f);
}

static void
test_arrows (void)
{
  Fixture  f;
  GString *samples = g_string_new (NULL);
  int      x, y;

  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  middle_of (&f, priel_time_picker_get_arrow (f.picker, PRIEL_TIME_MINUTES, TRUE), &x, &y);
  stroke (samples, 0, 0, x, y, 0, 0, 64);
  play (&f, samples, 300);
  g_assert_cmpint (f.last, ==, AT (0, 1, 0));
  g_assert_false (focused (&f));

  /* Held, it goes on by itself, and stops with the finger. */
  samples = g_string_new (NULL);
  stroke (samples, 0, 0, x, y, 0, 0, 1000);
  play (&f, samples, 0);
  g_test_message ("%u steps", f.notified);
  g_assert_cmpuint (f.notified, >=, 5);
  f.notified = 0;
  spin (300);
  g_assert_cmpuint (f.notified, ==, 0);
  fixture_clear (&f);
}

/* A fast finger past the end: the number stays in the field, however fast it was let go. */
static void
test_flick_past_the_end (void)
{
  Fixture f;

  fixture_init (&f, NULL, PRIEL_TIME_HOURS);
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
  priel_time_picker_set_seconds (f.picker, AT (99, 0, 0));
  drag (&f, -200, 48, 0);
  g_test_message ("the band: %.3f of a number", f.band);
  g_assert_cmpfloat (f.band, >, 0.4);
  g_assert_cmpfloat (f.band, <, 0.7);
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  fixture_clear (&f);
}

/* A hardware keyboard, by real key presses: it types into a number that only has the focus, with the
 * input method off. */
static void
test_hardware_keyboard (void)
{
  Fixture  f;
  GError  *error = NULL;
  gboolean done = FALSE;

  fixture_init (&f, NULL, PRIEL_TIME_HOURS);
  gtk_widget_grab_focus (GTK_WIDGET (f.watched));
  {
    /* 2, 1, Up in the minutes. */
    g_autoptr (GSubprocess) keys = g_subprocess_new (G_SUBPROCESS_FLAGS_NONE, &error, "python3", INJECT_PROGRAM,
                                                     "--keys", "0x32+0x31+0xff52", NULL);

    g_assert_no_error (error);
    g_subprocess_wait_async (keys, NULL, priel_test_inject_flag, &done);
    while (!done)
      g_main_context_iteration (NULL, TRUE);
    g_assert_true (g_subprocess_get_successful (keys));
  }
  spin (300);
  g_assert_false (priel_time_column_is_editing (f.watched));
  g_assert_cmpint (f.last, ==, AT (21, 1, 0));
  fixture_clear (&f);
}

static void
press_keys (const char *keysyms)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GSubprocess) keys = g_subprocess_new (G_SUBPROCESS_FLAGS_NONE, &error, "python3", INJECT_PROGRAM, "--keys", keysyms, NULL);
  gboolean done = FALSE;

  g_assert_no_error (error);
  g_subprocess_wait_async (keys, NULL, priel_test_inject_flag, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_true (g_subprocess_get_successful (keys));
  spin (300);
}

static void
count_cb (guint *count)
{
  ++*count;
}

/* Enter sets the time in a dialog, if the app wants that: the default button, once, with the digits
 * that were just typed. */
static void
test_enter_in_a_dialog (void)
{
  static const char *enters[] = { "0xff0d", "0xff8d" }; /* Return, KP_Enter */
  GtkWidget         *window = adw_window_new ();
  GtkWidget         *button = gtk_button_new_with_label ("Set Time");
  GtkWidget         *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  PrielTimePicker   *picker = PRIEL_TIME_PICKER (priel_time_picker_new ());
  AdwDialog         *dialog = adw_dialog_new ();
  guint              clicked = 0;

  gtk_window_set_default_size (GTK_WINDOW (window), 360, 700);
  adw_window_set_content (ADW_WINDOW (window), gtk_button_new_with_label ("Time"));
  gtk_window_present (GTK_WINDOW (window));
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (picker));
  gtk_box_append (GTK_BOX (box), button);
  g_signal_connect_swapped (button, "clicked", G_CALLBACK (count_cb), &clicked);
  adw_dialog_set_child (dialog, box);
  adw_dialog_set_default_widget (dialog, button);
  adw_dialog_set_focus (dialog, GTK_WIDGET (picker));
  adw_dialog_present (dialog, window);
  spin (700);

  /* Not by itself: the app may have more in its dialog than the time. */
  press_keys ("0x30+0x37");
  press_keys ("0x33+0x30+0xff0d");
  g_assert_cmpint (priel_time_picker_get_seconds (picker), ==, AT (7, 30, 0));
  g_assert_cmpuint (clicked, ==, 0);

  g_object_set (picker, "activates-default", TRUE, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (enters); i++) {
    press_keys (enters[i]);
    g_assert_cmpuint (clicked, ==, i + 1);
  }
  /* A focused AM is a button of its own and has its own Enter. */
  priel_time_picker_set_twelve_hour (picker, TRUE);
  priel_time_picker_set_seconds (picker, AT (19, 30, 0));
  spin (100);
  g_assert_true (gtk_widget_child_focus (priel_time_picker_get_half (picker), GTK_DIR_TAB_FORWARD));
  press_keys ("0xff52+0xff0d");
  g_assert_cmpint (priel_time_picker_get_seconds (picker), ==, AT (7, 30, 0));
  g_assert_cmpuint (clicked, ==, G_N_ELEMENTS (enters));
  gtk_widget_grab_focus (GTK_WIDGET (picker));

  /* With Ctrl it is somebody else's. */
  press_keys ("0xffe3+0xff0d");
  g_assert_cmpuint (clicked, ==, G_N_ELEMENTS (enters));
  gtk_window_destroy (GTK_WINDOW (window));
  spin (100);
}

/* Held at the end, an arrow says so once and not twenty times a second. */
static void
test_arrow_at_the_end (void)
{
  Fixture  f;
  GString *samples = g_string_new (NULL);
  int      x, y;

  fixture_init (&f, NULL, PRIEL_TIME_HOURS);
  priel_time_picker_set_mode (f.picker, PRIEL_TIME_PICKER_MODE_DURATION);
  priel_time_picker_set_seconds (f.picker, AT (98, 0, 0));
  middle_of (&f, priel_time_picker_get_arrow (f.picker, PRIEL_TIME_HOURS, TRUE), &x, &y);
  stroke (samples, 0, 0, x, y, 0, 0, 1200);
  play (&f, samples, 0);
  g_assert_cmpint (f.last, ==, AT (99, 0, 0));
  g_assert_cmpuint (priel_time_column_get_refused_count (f.watched), ==, 1);
  fixture_clear (&f);
}

/* Reduced motion: the finger still rolls, the coast is a jump. */
static void
test_reduced_motion (void)
{
  Fixture f;

  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  g_object_set (gtk_settings_get_default (), "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_REDUCE, NULL);
  drag (&f, -160, 96, 0);
  g_assert_false (f.moving);
  g_test_message ("%d minutes in %u steps", f.last / 60, f.notified);
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  g_assert_cmpint (f.last, !=, 0);
  g_object_set (gtk_settings_get_default (), "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  fixture_clear (&f);
}

/* The app holds the hours it was told, and the roll ends there. */
static void
hold_cb (PrielTimePicker   *picker,
         GParamSpec *pspec  G_GNUC_UNUSED,
         gpointer user_data G_GNUC_UNUSED)
{
  if (priel_time_picker_get_seconds (picker) > AT (0, 2, 0))
    priel_time_picker_set_seconds (picker, AT (0, 40, 0));
}

static void
test_set_during_a_roll (void)
{
  Fixture f;

  fixture_init (&f, NULL, PRIEL_TIME_MINUTES);
  g_signal_connect (f.picker, "notify::seconds", G_CALLBACK (hold_cb), NULL);
  drag (&f, -(6 * ROW), 640, 0);
  g_assert_cmpint (priel_time_picker_get_seconds (f.picker), ==, AT (0, 40, 0));
  g_assert_cmpfloat (priel_time_column_get_offset (f.watched), ==, 0);
  g_assert_false (priel_time_column_is_moving (f.watched));
  fixture_clear (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/time-picker-touch/follows", test_follows);
  g_test_add_func ("/time-picker-touch/flick-rests-on-a-number", test_flick_rests_on_a_number);
  g_test_add_func ("/time-picker-touch/catch", test_catch);
  g_test_add_func ("/time-picker-touch/tap", test_tap);
  g_test_add_func ("/time-picker-touch/end", test_end);
  g_test_add_func ("/time-picker-touch/catch-the-band", test_catch_the_band);
  g_test_add_func ("/time-picker-touch/follows-scaled", test_follows_scaled);
  g_test_add_func ("/time-picker-touch/in-a-scroll-view", test_in_a_scroll_view);
  g_test_add_func ("/time-picker-touch/arrows", test_arrows);
  g_test_add_func ("/time-picker-touch/flick-past-the-end", test_flick_past_the_end);
  g_test_add_func ("/time-picker-touch/hardware-keyboard", test_hardware_keyboard);
  g_test_add_func ("/time-picker-touch/enter-in-a-dialog", test_enter_in_a_dialog);
  g_test_add_func ("/time-picker-touch/arrow-at-the-end", test_arrow_at_the_end);
  g_test_add_func ("/time-picker-touch/reduced-motion", test_reduced_motion);
  g_test_add_func ("/time-picker-touch/set-during-a-roll", test_set_during_a_roll);
  return g_test_run ();
}
