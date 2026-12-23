/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The motion table of docs/design/refresh-view.md (M1 to M20) driven through the test seam of
 * src/priel-refresh-view-private.h, and the travel curve at its vectors. The rows that need a
 * second finger (M12, M13, M14) are in tests/refresh-view.c's injected traces. */

#include <adwaita.h>
#include <math.h>
#include <priel.h>

#include "ebb-haptics.h"
#include "priel-refresh-view-private.h"
#include "priel-test-log.h"

typedef struct
{
  GtkWidget        *window;
  PrielRefreshView *view;
  GtkWidget        *scrolled;
  GtkAdjustment    *vadj;
  guint             requests;
  guint             notifies;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end) {
    g_main_context_iteration (NULL, FALSE);
    g_usleep (1000);
  }
}

static void
settle (Fixture *f)
{
  for (int i = 0; i < 400 && priel_refresh_view_get_animating (f->view); i++)
    spin (10);
  spin (300);
}

static void
on_requested (PrielRefreshView *view G_GNUC_UNUSED,
              Fixture               *f)
{
  f->requests++;
}

static void
on_notify (GObject *object   G_GNUC_UNUSED,
           GParamSpec *pspec G_GNUC_UNUSED,
           Fixture          *f)
{
  f->notifies++;
}

static void
fixture_init (Fixture *f)
{
  GtkWidget *list = gtk_list_box_new ();

  memset (f, 0, sizeof *f);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE, NULL);
  for (int i = 0; i < 100; i++) {
    char *text = g_strdup_printf ("Row %d", i);

    gtk_list_box_append (GTK_LIST_BOX (list), gtk_label_new (text));
    g_free (text);
  }
  f->scrolled = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (f->scrolled), list);
  gtk_widget_set_vexpand (f->scrolled, TRUE);
  f->vadj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (f->scrolled));

  f->view = PRIEL_REFRESH_VIEW (priel_refresh_view_new ());
  priel_refresh_view_set_child (f->view, f->scrolled);
  g_signal_connect (f->view, "refresh-requested", G_CALLBACK (on_requested), f);
  g_signal_connect (f->view, "notify::refreshing", G_CALLBACK (on_notify), f);

  f->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (f->window), 360, 500);
  gtk_window_set_child (GTK_WINDOW (f->window), GTK_WIDGET (f->view));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (f->view)) && gtk_widget_get_width (GTK_WIDGET (f->view)) > 0); i++)
    spin (10);
  spin (300);
}

static void
fixture_done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
}

static void
scroll_down (Fixture *f)
{
  gtk_adjustment_set_value (f->vadj, 300);
  spin (200);
}

/* ---- the travel curve ---- */

/* docs/design/end-of-content.md, "One curve at every end": 0.55 x D / (D + 0.55 x) of finger travel x,
 * D the view's height, read from the widget. */
static double
band_of (double x,
         double d)
{
  return 0.55 * x * d / (d + 0.55 * x);
}

static void
test_vectors (void)
{
  Fixture f;
  double  pulls[] = { 0, 24, 48, 72, 143, 144, 145, 200, 400 };
  double  d;

  fixture_init (&f);
  d = gtk_widget_get_height (GTK_WIDGET (f.view));
  for (guint i = 0; i < G_N_ELEMENTS (pulls); i++)
    g_assert_cmpfloat_with_epsilon (priel_refresh_view_travel (f.view, pulls[i]), band_of (pulls[i], d), 1e-9);
  g_assert_cmpfloat (priel_refresh_view_travel (f.view, 100000), <, d);
  /* The arm distance uncovers the whole 48 px icon and more (end-of-content.md, "Arming"). */
  g_assert_cmpfloat (priel_refresh_view_travel (f.view, 144), >, 48);
  fixture_done (&f);
}

/* ---- M1 to M6 ---- */

static void
test_m1_m2_m3_m4_pull_follows (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 36);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, (int) round (priel_refresh_view_travel (f.view, 36)));
  g_assert_cmpfloat_with_epsilon (priel_refresh_view_get_cue_opacity (f.view), 0.25, 0.01);
  g_assert_false (priel_refresh_view_get_armed (f.view));

  priel_refresh_view_hold_pull (f.view, 144);
  g_assert_true (priel_refresh_view_get_armed (f.view));
  g_assert_cmpuint (priel_refresh_view_get_haptic_count (f.view, EBB_HAPTIC_ARMED), ==, 1);

  priel_refresh_view_hold_pull (f.view, 143);
  g_assert_false (priel_refresh_view_get_armed (f.view));
  priel_refresh_view_cancel_pull (f.view);
  fixture_done (&f);
}

static void
test_m5_release_below_arm (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 143);
  priel_refresh_view_release_pull (f.view, 0);
  settle (&f);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_false (priel_refresh_view_get_refreshing (f.view));
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  fixture_done (&f);
}

static void
test_m6_release_at_arm (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 144);
  priel_refresh_view_release_pull (f.view, 0);
  g_assert_true (priel_refresh_view_get_refreshing (f.view));
  g_assert_cmpuint (f.requests, ==, 1);
  g_assert_cmpuint (f.notifies, ==, 1);
  g_assert_cmpuint (priel_refresh_view_get_announcement_count (f.view), ==, 1);
  g_assert_cmpuint (priel_refresh_view_get_haptic_count (f.view, EBB_HAPTIC_COMMIT), ==, 1);
  g_assert_cmpstr (priel_refresh_view_get_indicator_page (f.view), ==, "spinner");
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 48);
  g_assert_false (priel_refresh_view_get_armed (f.view));
  fixture_done (&f);
}

/* ---- M7, M8 ---- */

static void
test_m7_close (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 150);
  priel_refresh_view_release_pull (f.view, 0);
  settle (&f);
  priel_refresh_view_set_refreshing (f.view, FALSE);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  g_assert_false (priel_refresh_view_get_refreshing (f.view));
  fixture_done (&f);
}

static void
test_m8_off_while_opening (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 150);
  priel_refresh_view_release_pull (f.view, 0);
  priel_refresh_view_set_refreshing (f.view, FALSE);
  g_assert_true (priel_refresh_view_get_animating (f.view));
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  g_assert_cmpuint (f.requests, ==, 1);
  fixture_done (&f);
}

/* ---- M9, M10, M11 ---- */

static void
test_m9_app_set_at_top (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  g_assert_cmpuint (priel_refresh_view_get_announcement_count (f.view), ==, 1);
  g_assert_cmpuint (f.requests, ==, 0);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 48);
  g_assert_cmpint (priel_refresh_view_get_form (f.view), ==, PRIEL_REFRESH_FORM_GAP);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 0);

  priel_refresh_view_set_refreshing (f.view, FALSE);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  /* M11: nothing of the indicator is left to see or to read. */
  g_assert_false (gtk_stack_get_visible_child (GTK_STACK (priel_refresh_view_get_indicator (f.view))) &&
                  gtk_widget_get_child_visible (priel_refresh_view_get_indicator (f.view)));
  fixture_done (&f);
}

static void
test_m10_on_while_closing (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 60);
  priel_refresh_view_release_pull (f.view, 0);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 48);
  g_assert_cmpuint (f.requests, ==, 0);
  fixture_done (&f);
}

/* ---- M15, M16 ---- */

static void
test_m15_cancel (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 90);
  priel_refresh_view_cancel_pull (f.view);
  settle (&f);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_false (priel_refresh_view_get_refreshing (f.view));
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  g_assert_cmpuint (priel_refresh_view_get_haptic_count (f.view, EBB_HAPTIC_COMMIT), ==, 0);
  fixture_done (&f);
}

static void
test_m16_app_set_during_pull (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 40);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  settle (&f);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 48);
  g_assert_false (priel_refresh_view_get_pulling (f.view));
  fixture_done (&f);
}

/* ---- M17 to M20 ---- */

static void
test_m17_m18_floating (void)
{
  Fixture f;

  fixture_init (&f);
  scroll_down (&f);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  g_assert_cmpuint (priel_refresh_view_get_announcement_count (f.view), ==, 1);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  g_assert_cmpint (priel_refresh_view_get_form (f.view), ==, PRIEL_REFRESH_FORM_FLOATING);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 300);
  g_assert_true (gtk_revealer_get_child_revealed (GTK_REVEALER (priel_refresh_view_get_floating (f.view))));

  priel_refresh_view_set_refreshing (f.view, FALSE);
  settle (&f);
  g_assert_false (gtk_revealer_get_child_revealed (GTK_REVEALER (priel_refresh_view_get_floating (f.view))));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 300);
  fixture_done (&f);
}

static void
test_m20_on_while_hiding (void)
{
  Fixture f;

  fixture_init (&f);
  scroll_down (&f);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  settle (&f);
  priel_refresh_view_set_refreshing (f.view, FALSE);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_form (f.view), ==, PRIEL_REFRESH_FORM_FLOATING);
  g_assert_true (gtk_revealer_get_child_revealed (GTK_REVEALER (priel_refresh_view_get_floating (f.view))));
  fixture_done (&f);
}

static void
test_m19_on_while_closing_scrolled (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_hold_pull (f.view, 60);
  scroll_down (&f);
  priel_refresh_view_release_pull (f.view, 0);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  g_assert_cmpuint (priel_refresh_view_get_announcement_count (f.view), ==, 1);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  g_assert_true (gtk_revealer_get_child_revealed (GTK_REVEALER (priel_refresh_view_get_floating (f.view))));
  fixture_done (&f);
}

/* ---- animations off ---- */

static void
test_off_jumps (void)
{
  Fixture f;

  fixture_init (&f);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", FALSE, NULL);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 48);
  g_assert_false (priel_refresh_view_get_animating (f.view));
  priel_refresh_view_set_refreshing (f.view, FALSE);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  fixture_done (&f);
}

/* ---- the handoff: the content leaves the finger at the finger's speed ---- */

typedef struct
{
  gint64 t[512];
  int    gap[512];
  guint  n;
} Frames;

static gboolean
on_tick (GtkWidget *widget G_GNUC_UNUSED,
         GdkFrameClock    *clock,
         gpointer          data)
{
  Frames  *fr = data;
  Fixture *f = g_object_get_data (G_OBJECT (widget), "fixture");

  if (fr->n < G_N_ELEMENTS (fr->t)) {
    fr->t[fr->n] = gdk_frame_clock_get_frame_time (clock);
    fr->gap[fr->n] = priel_refresh_view_get_gap (f->view);
    fr->n++;
  }
  return TRUE;
}

/* The settle is a critically damped spring of stiffness 1000, so after a release at velocity v
 * from a gap x0 the gap is (x0 + (v + w x0) t) e^(-w t). Its derivative at t = 0 is v, the
 * finger's velocity: this checks the trajectory the widget draws against that curve, at every
 * frame, with the start time fitted inside the first frame interval. */
static void
test_handoff_continuity (void)
{
  Fixture f;
  Frames  fr = { 0 };
  double  x0, v = 800, w = sqrt (1000.0), best = 1e9;
  gint64  release;
  guint   id;

  fixture_init (&f);
  x0 = priel_refresh_view_travel (f.view, 40);
  g_object_set_data (G_OBJECT (f.view), "fixture", &f);
  id = gtk_widget_add_tick_callback (GTK_WIDGET (f.view), on_tick, &fr, NULL);
  priel_refresh_view_hold_pull (f.view, 40);
  spin (100);
  fr.n = 0;
  release = gdk_frame_clock_get_frame_time (gtk_widget_get_frame_clock (GTK_WIDGET (f.view)));
  priel_refresh_view_release_pull (f.view, v);
  settle (&f);
  gtk_widget_remove_tick_callback (GTK_WIDGET (f.view), id);

  g_assert_cmpuint (fr.n, >, 5);
  for (int off = 0; off <= 17000; off += 500) {
    double worst = 0;

    for (guint i = 0; i < fr.n; i++) {
      double t = (fr.t[i] - release - off) / 1e6;

      if (t < 0)
        continue;
      worst = MAX (worst, fabs ((x0 + (v + w * x0) * t) * exp (-w * t) - fr.gap[i]));
    }
    best = MIN (best, worst);
  }
  g_test_message ("worst deviation from the spring %.2f px", best);
  g_assert_cmpfloat (best, <, 0.1 * v / 60 + 2);
  fixture_done (&f);
}

/* The app that is offline takes `refreshing` back in its own notify handler. */
static void
refuse_cb (PrielRefreshView *view)
{
  if (priel_refresh_view_get_refreshing (view))
    priel_refresh_view_set_refreshing (view, FALSE);
}

static void
test_taken_back_in_notify (gconstpointer data)
{
  Fixture f;

  fixture_init (&f);
  if (GPOINTER_TO_INT (data))
    scroll_down (&f);
  g_signal_connect (f.view, "notify::refreshing", G_CALLBACK (refuse_cb), NULL);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  settle (&f);
  g_assert_false (priel_refresh_view_get_refreshing (f.view));
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  g_assert_false (gtk_revealer_get_child_revealed (GTK_REVEALER (priel_refresh_view_get_floating (f.view))));
  g_assert_cmpint (priel_refresh_view_get_form (f.view), ==, PRIEL_REFRESH_FORM_NONE);
  fixture_done (&f);
}

/* On, off and on again while the gap opens, on content that has scrolled away: one indicator. */
static void
test_on_again_while_opening (void)
{
  Fixture f;

  fixture_init (&f);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  for (int i = 0; i < 100 && priel_refresh_view_get_gap (f.view) < 5; i++)
    spin (2);
  priel_refresh_view_set_refreshing (f.view, FALSE);
  gtk_adjustment_set_value (f.vadj, 300);
  priel_refresh_view_set_refreshing (f.view, TRUE);
  settle (&f);
  g_assert_false (gtk_revealer_get_child_revealed (GTK_REVEALER (priel_refresh_view_get_floating (f.view))));
  g_assert_cmpint (priel_refresh_view_get_form (f.view), ==, PRIEL_REFRESH_FORM_GAP);
  priel_refresh_view_set_refreshing (f.view, FALSE);
  settle (&f);
  g_assert_cmpint (priel_refresh_view_get_gap (f.view), ==, 0);
  g_assert_cmpint (priel_refresh_view_get_form (f.view), ==, PRIEL_REFRESH_FORM_NONE);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/refresh-view-motion/vectors", test_vectors);
  g_test_add_func ("/refresh-view-motion/m1-m4-pull-follows", test_m1_m2_m3_m4_pull_follows);
  g_test_add_func ("/refresh-view-motion/m5-release-below-arm", test_m5_release_below_arm);
  g_test_add_func ("/refresh-view-motion/m6-release-at-arm", test_m6_release_at_arm);
  g_test_add_func ("/refresh-view-motion/m7-close", test_m7_close);
  g_test_add_func ("/refresh-view-motion/m8-off-while-opening", test_m8_off_while_opening);
  g_test_add_func ("/refresh-view-motion/m9-app-set-at-top", test_m9_app_set_at_top);
  g_test_add_func ("/refresh-view-motion/m10-on-while-closing", test_m10_on_while_closing);
  g_test_add_func ("/refresh-view-motion/m15-cancel", test_m15_cancel);
  g_test_add_func ("/refresh-view-motion/m16-app-set-during-pull", test_m16_app_set_during_pull);
  g_test_add_func ("/refresh-view-motion/m17-m18-floating", test_m17_m18_floating);
  g_test_add_func ("/refresh-view-motion/m19-on-while-closing-scrolled", test_m19_on_while_closing_scrolled);
  g_test_add_func ("/refresh-view-motion/m20-on-while-hiding", test_m20_on_while_hiding);
  g_test_add_func ("/refresh-view-motion/animations-off-jump", test_off_jumps);
  g_test_add_func ("/refresh-view-motion/handoff-continuity", test_handoff_continuity);
  g_test_add_data_func ("/refresh-view-motion/taken-back-in-notify/top", GINT_TO_POINTER (0), test_taken_back_in_notify);
  g_test_add_data_func ("/refresh-view-motion/taken-back-in-notify/scrolled", GINT_TO_POINTER (1), test_taken_back_in_notify);
  g_test_add_func ("/refresh-view-motion/on-again-while-opening", test_on_again_while_opening);
  return g_test_run ();
}
