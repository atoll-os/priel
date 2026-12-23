/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielKeyboardInset on real widgets: without a shell the bottom widget is never touched; a
 * motion moves it on the frame clock by a transform alone, the layout changes once, and the
 * scroller (a GtkScrolledWindow or a PrielScrollView) stays at its end. Runs under headless-run, whose private session bus has no
 * vibeos.Shell. */

#include <adwaita.h>
#include <priel.h>

#include "priel-keyboard-inset-private.h"
#include "priel-test-log.h"

#define MS 1000

typedef struct
{
  GtkWidget          *window;
  GtkWidget          *scroller;
  GtkWidget          *bottom;
  PrielKeyboardInset *inset;
} Fixture;

static gboolean
wait_for (gboolean (*cond) (Fixture *),
          Fixture *f)
{
  gint64 until = g_get_monotonic_time () + 10 * G_USEC_PER_SEC;

  while (!cond (f) && g_get_monotonic_time () < until)
    g_main_context_iteration (NULL, TRUE);
  return cond (f);
}

static gboolean
ready (Fixture *f)
{
  return gtk_widget_get_mapped (f->bottom) && gtk_widget_get_height (f->scroller) > 0;
}

static gboolean
bound (Fixture *f)
{
  return priel_keyboard_inset_get_bound (f->inset);
}

static gboolean
idle (Fixture *f)
{
  return !priel_keyboard_inset_get_moving (f->inset);
}

static void
frames (Fixture *f,
        int      n)
{
  GdkFrameClock *clock = gtk_widget_get_frame_clock (f->window);

  for (int i = 0; i < n; i++) {
    gint64 frame = gdk_frame_clock_get_frame_counter (clock);

    gtk_widget_queue_draw (f->window);
    while (gdk_frame_clock_get_frame_counter (clock) == frame)
      g_main_context_iteration (NULL, TRUE);
  }
}

static double
bottom_y (Fixture *f)
{
  graphene_rect_t bounds;

  g_assert_true (gtk_widget_compute_bounds (f->bottom, f->window, &bounds));
  return bounds.origin.y;
}

static GtkAdjustment *
vadjustment (GtkWidget *scroller)
{
  GtkAdjustment *adj = NULL;

  g_object_get (scroller, "vadjustment", &adj, NULL);
  g_object_unref (adj); /* the scroller keeps it */
  return adj;
}

static double
to_end (Fixture *f)
{
  GtkAdjustment *adj = vadjustment (f->scroller);

  return gtk_adjustment_get_upper (adj) - gtk_adjustment_get_page_size (adj) -
         gtk_adjustment_get_value (adj);
}

typedef enum {
  KIND_SCROLLED_WINDOW,
  KIND_SCROLL_VIEW,
} ScrollerKind;

static GtkWidget *
scroller_new (ScrollerKind kind,
              GtkWidget   *child)
{
  GtkWidget *scroller;

  if (kind == KIND_SCROLL_VIEW) {
    scroller = priel_scroll_view_new ();
    priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (scroller), child);
  } else {
    scroller = gtk_scrolled_window_new ();
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), child);
  }
  return scroller;
}

static void
fixture_setup (Fixture     *f,
               ScrollerKind kind)
{
  GtkWidget     *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget     *list = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkAdjustment *adj;

  for (int i = 0; i < 60; i++) {
    char *text = g_strdup_printf ("Message %d", i);

    gtk_box_append (GTK_BOX (list), gtk_label_new (text));
    g_free (text);
  }
  f->scroller = scroller_new (kind, list);
  gtk_widget_set_vexpand (f->scroller, TRUE);
  f->bottom = gtk_entry_new ();
  gtk_widget_set_margin_bottom (f->bottom, 12);
  gtk_box_append (GTK_BOX (box), f->scroller);
  gtk_box_append (GTK_BOX (box), f->bottom);

  f->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (f->window), 360, 700);
  gtk_window_set_child (GTK_WINDOW (f->window), box);
  gtk_window_present (GTK_WINDOW (f->window));
  g_assert_true (wait_for (ready, f));

  f->inset = priel_keyboard_inset_new (GTK_WINDOW (f->window));
  priel_keyboard_inset_assume_active (f->inset);
  priel_keyboard_inset_set_bottom_widget (f->inset, f->bottom);
  priel_keyboard_inset_set_scroller (f->inset, f->scroller);
  g_assert_true (priel_keyboard_inset_get_scroller (f->inset) == f->scroller);
  g_assert_true (wait_for (bound, f));

  adj = vadjustment (f->scroller);
  gtk_adjustment_set_value (adj, gtk_adjustment_get_upper (adj));
  frames (f, 2);
}

static void
fixture_teardown (Fixture *f)
{
  g_clear_object (&f->inset);
  gtk_window_destroy (GTK_WINDOW (f->window));
}

/* No shell on this bus: no inset, no margin, no transform. */
static void
test_no_shell (void)
{
  Fixture f = { 0 };
  double  y;

  fixture_setup (&f, KIND_SCROLLED_WINDOW);
  y = bottom_y (&f);
  frames (&f, 5);
  g_assert_false (priel_keyboard_inset_get_available (f.inset));
  g_assert_cmpint (priel_keyboard_inset_get_inset (f.inset), ==, 0);
  g_assert_cmpint (gtk_widget_get_margin_bottom (f.bottom), ==, 12);
  g_assert_cmpfloat (bottom_y (&f), ==, y);
  fixture_teardown (&f);
}

static void
check_frame (Fixture *f,
             double   rest)
{
  double translation = priel_keyboard_inset_get_translation (f->inset);

  /* The bottom widget is where its layout puts it plus the transform: nothing else moved. */
  g_assert_cmpfloat_with_epsilon (bottom_y (f), rest + translation, 0.01);
}

/* Show and hide on the frame clock: the composer follows the keys frame by frame and the layout
 * changes once each way; the transcript stays at its end. */
static void
test_show_hide (gconstpointer data)
{
  Fixture f = { 0 };
  double  y, scroller_height;
  int     sampled = 0;

  fixture_setup (&f, GPOINTER_TO_INT (data));
  y = bottom_y (&f);
  scroller_height = gtk_widget_get_height (f.scroller);
  g_assert_cmpfloat (to_end (&f), <, 0.5);

  priel_keyboard_inset_feed_motion (f.inset, 0, 300, g_get_monotonic_time (), 200, "ease-out-cubic");
  while (priel_keyboard_inset_get_moving (f.inset)) {
    frames (&f, 1);
    if (priel_keyboard_inset_get_moving (f.inset)) {
      check_frame (&f, y);
      g_assert_cmpint (gtk_widget_get_margin_bottom (f.bottom), ==, 12);
      g_assert_cmpfloat (gtk_widget_get_height (f.scroller), ==, scroller_height);
      sampled++;
    }
  }
  g_assert_cmpint (sampled, >, 0);
  frames (&f, 2);
  g_assert_cmpint (priel_keyboard_inset_get_inset (f.inset), ==, 300);
  g_assert_cmpint (gtk_widget_get_margin_bottom (f.bottom), ==, 312);
  g_assert_cmpfloat (priel_keyboard_inset_get_translation (f.inset), ==, 0);
  g_assert_cmpfloat_with_epsilon (bottom_y (&f), y - 300, 0.01);
  g_assert_cmpfloat_with_epsilon (gtk_widget_get_height (f.scroller), scroller_height - 300, 0.01);
  g_assert_cmpfloat (to_end (&f), <, 0.5);

  priel_keyboard_inset_feed_motion (f.inset, 300, 0, g_get_monotonic_time (), 190, "ease-in-quad");
  g_assert_cmpint (gtk_widget_get_margin_bottom (f.bottom), ==, 12);
  frames (&f, 1);
  sampled = 0;
  while (priel_keyboard_inset_get_moving (f.inset)) {
    check_frame (&f, y);
    frames (&f, 1);
    sampled++;
  }
  g_assert_cmpint (sampled, >, 0);
  frames (&f, 2);
  g_assert_cmpfloat_with_epsilon (bottom_y (&f), y, 0.01);
  g_assert_cmpfloat (to_end (&f), <, 0.5);
  g_assert_true (wait_for (idle, &f));

  /* Unset, the widget gets its own margin back. */
  priel_keyboard_inset_feed_motion (f.inset, 0, 200, g_get_monotonic_time (), 0, "linear");
  g_assert_cmpint (gtk_widget_get_margin_bottom (f.bottom), ==, 212);
  priel_keyboard_inset_set_bottom_widget (f.inset, NULL);
  g_assert_cmpint (gtk_widget_get_margin_bottom (f.bottom), ==, 12);
  fixture_teardown (&f);
}

/* The scroller is any widget with a vadjustment: the two scrollers Priel apps use, a
 * GtkScrollable, nothing else; a replaced adjustment is followed. */
static void
test_scroller_kinds (void)
{
  PrielKeyboardInset *inset = g_object_new (PRIEL_TYPE_KEYBOARD_INSET, NULL);
  GParamSpec         *pspec = g_object_class_find_property (G_OBJECT_GET_CLASS (inset), "scroller");
  GtkWidget          *scrolled = g_object_ref_sink (gtk_scrolled_window_new ());
  GtkWidget          *view = g_object_ref_sink (priel_scroll_view_new ());
  GtkWidget          *viewport = g_object_ref_sink (gtk_viewport_new (NULL, NULL));
  GtkWidget          *label = g_object_ref_sink (gtk_label_new ("no adjustment"));
  GtkAdjustment      *replacement = g_object_ref_sink (gtk_adjustment_new (0, 0, 1000, 1, 10, 100));

  g_assert_true (pspec->value_type == GTK_TYPE_WIDGET);
  priel_keyboard_inset_set_scroller (inset, view);
  g_assert_true (priel_keyboard_inset_get_scroller (inset) == view);
  priel_keyboard_inset_set_scroller (inset, viewport);
  g_assert_true (priel_keyboard_inset_get_scroller (inset) == viewport);
  priel_keyboard_inset_set_scroller (inset, scrolled);
  g_assert_true (priel_keyboard_inset_get_scroller (inset) == scrolled);
  g_assert_true (priel_keyboard_inset_get_adjustment (inset) ==
                 gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scrolled)));
  gtk_scrolled_window_set_vadjustment (GTK_SCROLLED_WINDOW (scrolled), replacement);
  g_assert_true (priel_keyboard_inset_get_adjustment (inset) == replacement);

  g_test_expect_message ("Priel", G_LOG_LEVEL_CRITICAL, "*find_vadjustment*");
  priel_keyboard_inset_set_scroller (inset, label);
  g_test_assert_expected_messages ();
  g_assert_true (priel_keyboard_inset_get_scroller (inset) == scrolled);

  /* A scroller that goes away takes nothing down with it. */
  priel_keyboard_inset_set_scroller (inset, view);
  g_clear_object (&view);
  g_assert_null (priel_keyboard_inset_get_scroller (inset));
  priel_keyboard_inset_set_scroller (inset, NULL);
  g_assert_null (priel_keyboard_inset_get_adjustment (inset));

  g_object_unref (inset);
  g_object_unref (replacement);
  g_object_unref (label);
  g_object_unref (viewport);
  g_object_unref (scrolled);
}

/* The page with the first bottom widget is gone; the next one's follows the keys too. */
static void
test_next_bottom_widget (void)
{
  Fixture    f = { 0 };
  GtkWidget *box;
  double     y, moved = 0;

  fixture_setup (&f, KIND_SCROLLED_WINDOW);
  for (int i = 0; i < 2; i++) {
    priel_keyboard_inset_feed_motion (f.inset, i ? 300 : 0, i ? 0 : 300, g_get_monotonic_time (), 100, "linear");
    while (priel_keyboard_inset_get_moving (f.inset))
      frames (&f, 1);
  }
  box = gtk_widget_get_parent (f.bottom);
  gtk_box_remove (GTK_BOX (box), f.bottom);
  g_assert_null (priel_keyboard_inset_get_bottom_widget (f.inset));
  f.bottom = gtk_entry_new ();
  gtk_box_append (GTK_BOX (box), f.bottom);
  priel_keyboard_inset_set_bottom_widget (f.inset, f.bottom);
  frames (&f, 3);
  y = bottom_y (&f);
  priel_keyboard_inset_feed_motion (f.inset, 0, 300, g_get_monotonic_time (), 200, "linear");
  while (priel_keyboard_inset_get_moving (f.inset)) {
    frames (&f, 1);
    if (priel_keyboard_inset_get_moving (f.inset)) {
      check_frame (&f, y);
      moved = MIN (moved, priel_keyboard_inset_get_translation (f.inset));
    }
  }
  g_assert_cmpfloat (moved, <, -20);
  fixture_teardown (&f);
}

int
main (int   argc,
      char *argv[])
{
  gtk_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();

  g_test_add_func ("/keyboard-inset-display/no-shell", test_no_shell);
  g_test_add_data_func ("/keyboard-inset-display/show-hide", GINT_TO_POINTER (KIND_SCROLLED_WINDOW),
                        test_show_hide);
  g_test_add_data_func ("/keyboard-inset-display/show-hide-scroll-view",
                        GINT_TO_POINTER (KIND_SCROLL_VIEW), test_show_hide);
  g_test_add_func ("/keyboard-inset-display/scroller-kinds", test_scroller_kinds);

  g_test_add_func ("/keyboard-inset-display/next-bottom-widget", test_next_bottom_widget);
  return g_test_run ();
}
