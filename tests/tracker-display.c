/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The tracker on real widgets, fed by touch injected through the private compositor (bench/inject).
 * What the seam cannot show: that a claim happens at the right moment and that an ancestor's
 * gesture keeps the sequences the tracker does not take. */

#include <adwaita.h>
#include <math.h>

#include "ebb-swipe-tracker-private.h"
#include "priel-adwaita-preset.h"
#include "priel-test-inject.h"
#include "priel-test-log.h"

typedef struct
{
  guint  begins, updates, ends;
  double first_update;
} Seen;

static void
on_begin (EbbSwipeTracker *t G_GNUC_UNUSED,
          int device         G_GNUC_UNUSED,
          Seen              *seen)
{
  seen->begins++;
}

static void
on_update (EbbSwipeTracker *t G_GNUC_UNUSED,
           double             offset,
           int device         G_GNUC_UNUSED,
           Seen              *seen)
{
  if (seen->updates++ == 0)
    seen->first_update = offset;
}

static void
on_end (EbbSwipeTracker *t G_GNUC_UNUSED,
        double offset      G_GNUC_UNUSED,
        double velocity    G_GNUC_UNUSED,
        int device         G_GNUC_UNUSED,
        Seen              *seen)
{
  seen->ends++;
}

static EbbSwipeTracker *
attach (GtkWidget     *widget,
        GtkOrientation orientation,
        Seen          *seen)
{
  EbbPreset        preset;
  EbbSwipeTracker *t;

  priel_adwaita_preset (orientation == GTK_ORIENTATION_VERTICAL, &preset);
  t = ebb_swipe_tracker_new (widget, orientation, &preset);
  g_signal_connect (t, "begin", G_CALLBACK (on_begin), seen);
  g_signal_connect (t, "update", G_CALLBACK (on_update), seen);
  g_signal_connect (t, "end", G_CALLBACK (on_end), seen);
  return t;
}

static GtkWidget *
fill (void)
{
  GtkWidget *w = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  gtk_widget_set_hexpand (w, TRUE);
  gtk_widget_set_vexpand (w, TRUE);
  return w;
}

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static GtkWidget *
show (GtkWidget *child)
{
  GtkWidget *window = gtk_window_new ();

  gtk_window_set_child (GTK_WINDOW (window), child);
  gtk_window_fullscreen (GTK_WINDOW (window));
  gtk_window_present (GTK_WINDOW (window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (child) && gtk_widget_get_width (child) > 0); i++)
    spin (10);
  spin (300);
  return window;
}

static void
inject (const char *name)
{
  char *trace = g_strdup_printf ("%s.trace", name);
  char *path = g_build_filename (TRACE_DIR, trace, NULL);

  priel_test_inject_trace (path, 800);
  g_free (path);
  g_free (trace);
}

static void
test_begins_after_threshold (void)
{
  Seen             seen = { 0 };
  GtkWidget       *area = fill ();
  EbbSwipeTracker *t = attach (area, GTK_ORIENTATION_HORIZONTAL, &seen);
  GtkWidget       *window = show (area);

  inject ("slow-drag");
  g_assert_cmpuint (seen.begins, ==, 1);
  g_assert_cmpuint (seen.ends, ==, 1);
  /* The first report is at the threshold, never before it. */
  g_assert_cmpfloat (seen.first_update, >=, 16);
  g_assert_cmpfloat (seen.first_update, <, 16 + 8);

  gtk_window_destroy (GTK_WINDOW (window));
  g_object_unref (t);
}

static void
test_other_axis_leaves_scrolling (void)
{
  Seen             seen = { 0 };
  GtkWidget       *wrapper = fill ();
  GtkWidget       *scrolled = gtk_scrolled_window_new ();
  GtkWidget       *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  EbbSwipeTracker *t = attach (wrapper, GTK_ORIENTATION_HORIZONTAL, &seen);
  GtkWidget       *window;
  double           value;

  gtk_widget_set_size_request (content, -1, 6000);
  gtk_widget_set_hexpand (scrolled, TRUE);
  gtk_widget_set_vexpand (scrolled, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), content);
  gtk_box_append (GTK_BOX (wrapper), scrolled);
  window = show (wrapper);

  inject ("vertical-scroll");
  value = gtk_adjustment_get_value (gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scrolled)));
  g_test_message ("vadjustment %.1f", value);
  g_assert_cmpuint (seen.begins, ==, 0);
  g_assert_cmpuint (seen.ends, ==, 0);
  g_assert_cmpfloat (value, >, 50);

  gtk_window_destroy (GTK_WINDOW (window));
  g_object_unref (t);
}

static void
test_disabled_direction_pops (void)
{
  Seen               seen = { 0 };
  GtkWidget         *view = adw_navigation_view_new ();
  GtkWidget         *root_content = fill ();
  GtkWidget         *top_content = fill ();
  AdwNavigationPage *root = adw_navigation_page_new (root_content, "Root");
  AdwNavigationPage *top = adw_navigation_page_new (top_content, "Top");
  EbbSwipeTracker   *t = attach (top_content, GTK_ORIENTATION_HORIZONTAL, &seen);
  GtkWidget         *window;

  /* The back swipe goes right; this direction is the tracker's to give up. */
  ebb_swipe_tracker_set_direction_enabled (t, EBB_SWIPE_POSITIVE, FALSE);
  adw_navigation_view_add (ADW_NAVIGATION_VIEW (view), root);
  adw_navigation_view_push (ADW_NAVIGATION_VIEW (view), top);
  gtk_widget_set_hexpand (view, TRUE);
  gtk_widget_set_vexpand (view, TRUE);
  window = show (view);
  g_assert_true (adw_navigation_view_get_visible_page (ADW_NAVIGATION_VIEW (view)) == top);

  inject ("flick");
  g_assert_cmpuint (seen.begins, ==, 0);
  g_assert_cmpuint (seen.ends, ==, 0);
  g_assert_true (adw_navigation_view_get_visible_page (ADW_NAVIGATION_VIEW (view)) == root);

  gtk_window_destroy (GTK_WINDOW (window));
  g_object_unref (t);
}

static gboolean
dispose_now (gpointer data)
{
  g_object_run_dispose (G_OBJECT (data));
  return G_SOURCE_REMOVE;
}

static void
on_update_dispose (EbbSwipeTracker *t,
                   double offset    G_GNUC_UNUSED,
                   int device       G_GNUC_UNUSED,
                   gpointer         armed)
{
  if (!g_atomic_int_compare_and_exchange ((int *) armed, 0, 1))
    return;
  g_idle_add (dispose_now, t);
}

static void
test_dispose_during_gesture (void)
{
  Seen             seen = { 0 };
  GtkWidget       *area = fill ();
  EbbSwipeTracker *t = attach (area, GTK_ORIENTATION_HORIZONTAL, &seen);
  GtkWidget       *window = show (area);
  int              armed = 0;

  g_signal_connect (t, "update", G_CALLBACK (on_update_dispose), &armed);
  inject ("slow-drag");
  g_assert_cmpuint (seen.begins, ==, 1);
  /* The tracker is gone from the widget: the rest of the touch reaches nobody, and a second touch
   * is harmless. */
  inject ("flick");

  gtk_window_destroy (GTK_WINDOW (window));
  g_object_unref (t);
}

/* A two-finger scroll across the axis is refused. When it ends, the tracker is ready again: a
 * laptop without a touchscreen has no other event that could wake it. */
static void
test_refused_scroll_ends (void)
{
  Seen             seen = { 0 };
  GtkWidget       *area = fill ();
  EbbSwipeTracker *t = attach (area, GTK_ORIENTATION_HORIZONTAL, &seen);
  GListModel      *controllers = gtk_widget_observe_controllers (area);
  guint            told = 0;

  ebb_swipe_tracker_feed_scroll (t, 0.5, 10, 0);
  g_assert_cmpint (ebb_swipe_tracker_get_state (t), ==, EBB_SWIPE_STATE_REJECTED);
  for (guint i = 0; i < g_list_model_get_n_items (controllers); i++) {
    GtkEventController *c = g_list_model_get_item (controllers, i);

    if (GTK_IS_EVENT_CONTROLLER_SCROLL (c)) {
      g_signal_emit_by_name (c, "scroll-end");
      told++;
    }
    g_object_unref (c);
  }
  g_assert_cmpuint (told, ==, 1);
  g_assert_cmpint (ebb_swipe_tracker_get_state (t), ==, EBB_SWIPE_STATE_IDLE);
  ebb_swipe_tracker_feed_scroll (t, 10, 0, 100);
  g_assert_cmpuint (seen.begins, ==, 1);

  g_object_unref (controllers);
  g_object_unref (t);
  g_object_ref_sink (area);
  g_object_unref (area);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/tracker-display/begins-after-threshold", test_begins_after_threshold);
  g_test_add_func ("/tracker-display/other-axis-leaves-scrolling", test_other_axis_leaves_scrolling);
  g_test_add_func ("/tracker-display/disabled-direction-pops", test_disabled_direction_pops);
  g_test_add_func ("/tracker-display/dispose-during-gesture", test_dispose_during_gesture);
  g_test_add_func ("/tracker-display/refused-scroll-ends", test_refused_scroll_ends);
  return g_test_run ();
}
