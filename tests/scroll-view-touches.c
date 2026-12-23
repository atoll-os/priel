/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielScrollView on real widgets, fed by touch injected through the private compositor
 * (bench/inject): the traces of docs/design/scroll-view.md "The gesture", "Fling" and "Meeting the
 * others". A flick coasts after the lift, a second flick on the coast stands alone, a sideways drag on
 * a vertical list is not the view's, and a PrielRefreshView around it keeps its pull. */

#include <adwaita.h>
#include <glib/gstdio.h>
#include <math.h>
#include <priel.h>

#include "ebb-fling.h"
#include "priel-adwaita-preset.h"
#include "priel-refresh-view-private.h"
#include "priel-scroll-view-private.h"
#include "priel-test-inject.h"
#include "priel-test-log.h"

typedef struct
{
  GtkWidget       *window;
  GtkWidget       *refresh;
  PrielScrollView *view;
  GtkAdjustment   *vadj;
  guint            requests;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
on_requested (PrielRefreshView *view G_GNUC_UNUSED,
              Fixture               *f)
{
  f->requests++;
}

static GtkWidget *
make_list_box (void)
{
  GtkWidget *list = gtk_list_box_new ();

  for (int i = 0; i < 400; i++) {
    char *text = g_strdup_printf ("Row %d", i);

    gtk_list_box_append (GTK_LIST_BOX (list), gtk_label_new (text));
    g_free (text);
  }
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  return list;
}

static void
item_setup (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
            GtkListItem                      *item)
{
  gtk_list_item_set_child (item, gtk_label_new ("Row"));
}

/* What an application puts in the view: a GtkListView, here in the AdwClampScrollable the demo
 * uses. A GtkListView re-derives the scroll value from its anchor item in every allocation, so the
 * value the widget reads back is a pixel or two off the one it wrote. */
static GtkWidget *
make_clamped_list_view (void)
{
  GtkStringList      *strings = gtk_string_list_new (NULL);
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  GtkWidget          *clamp = adw_clamp_scrollable_new ();

  for (int i = 0; i < 400; i++)
    gtk_string_list_append (strings, "Row");
  g_signal_connect (factory, "setup", G_CALLBACK (item_setup), NULL);
  adw_clamp_scrollable_set_child (ADW_CLAMP_SCROLLABLE (clamp),
                                  gtk_list_view_new (GTK_SELECTION_MODEL (gtk_no_selection_new (G_LIST_MODEL (strings))),
                                                     factory));
  return clamp;
}

static void
fixture_init_child (Fixture   *f,
                    gboolean   refresh,
                    GtkWidget *list)
{
  memset (f, 0, sizeof *f);
  /* The traces of bench/gen-trace.py claim at 16 px; the widget reads the setting at drag-begin. */
  g_object_set (gtk_settings_get_default (), "gtk-dnd-drag-threshold", 16, NULL);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE, NULL);

  f->view = PRIEL_SCROLL_VIEW (priel_scroll_view_new ());
  priel_scroll_view_set_hscrollbar_policy (f->view, GTK_POLICY_NEVER);
  priel_scroll_view_set_vscrollbar_policy (f->view, GTK_POLICY_EXTERNAL);
  priel_scroll_view_set_child (f->view, list);
  gtk_widget_set_vexpand (GTK_WIDGET (f->view), TRUE);
  f->vadj = priel_scroll_view_get_vadjustment (f->view);

  f->window = gtk_window_new ();
  if (refresh) {
    f->refresh = priel_refresh_view_new ();
    priel_refresh_view_set_child (PRIEL_REFRESH_VIEW (f->refresh), GTK_WIDGET (f->view));
    g_signal_connect (f->refresh, "refresh-requested", G_CALLBACK (on_requested), f);
    gtk_window_set_child (GTK_WINDOW (f->window), f->refresh);
  } else {
    gtk_window_set_child (GTK_WINDOW (f->window), GTK_WIDGET (f->view));
  }
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (f->view)) && gtk_widget_get_width (GTK_WIDGET (f->view)) > 0); i++)
    spin (10);
  spin (300);
}

static void
fixture_init (Fixture *f,
              gboolean refresh)
{
  fixture_init_child (f, refresh, make_list_box ());
}

static void
inject (const char *name)
{
  char *trace = g_strdup_printf ("%s.trace", name);
  char *path = g_build_filename (TRACE_DIR, trace, NULL);

  priel_test_inject_trace (path, 2500);
  g_free (path);
  g_free (trace);
}

static void
settle (Fixture *f)
{
  for (int i = 0; i < 300 && priel_scroll_view_get_motion (f->view, GTK_ORIENTATION_VERTICAL) != PRIEL_SCROLL_MOTION_NONE; i++)
    spin (10);
}

static double
displacement (Fixture *f)
{
  return priel_scroll_view_get_displacement (f->view, GTK_ORIENTATION_VERTICAL);
}

/* The velocity the last release handed to the fling, px/s. The injector stamps its events with the
 * wall clock, so on a loaded machine the same trace hands over anything from ~480 to ~1700 px/s;
 * the tests compare the coast with what the curve makes of THIS velocity, never with a fixed
 * distance. */
static double
released_velocity (Fixture *f)
{
  double *handed = g_object_get_data (G_OBJECT (f->view), "priel-release-velocity");

  g_assert_nonnull (handed);
  return fabs (*handed);
}

static double
curve_distance (double velocity)
{
  EbbScrollPreset preset;
  EbbFling        fling;

  priel_adwaita_scroll_preset (&preset);
  ebb_fling_init (&fling, preset.fling_friction, preset.fling_ppi);
  ebb_fling_start (&fling, velocity);
  return fabs (ebb_fling_distance (&fling));
}

static void
test_drag_scrolls (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  inject ("vertical-scroll");
  settle (&f);
  /* 300 px of travel less the 16 px swallowed, and a short coast at the end of the trace. */
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, 250);
  g_assert_cmpfloat (displacement (&f), ==, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

/* 200 px dragged, 16 of them swallowed by the slop. */
#define DRAGGED 184.0

static void
test_fling_coasts_after_the_lift (void)
{
  Fixture f;
  double  want;

  fixture_init (&f, FALSE);
  inject ("fling");
  settle (&f);
  want = curve_distance (released_velocity (&f));
  g_test_message ("handed %.0f px/s, value %.1f of %.1f + %.1f",
                  released_velocity (&f), gtk_adjustment_get_value (f.vadj), DRAGGED, want);
  /* The drag, then the curve's coast for the velocity the release really handed over. A cut coast
   * is ~16 px (P72), far below this whatever the velocity was. */
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, DRAGGED + want * 0.8);
  g_assert_cmpfloat (displacement (&f), ==, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

/* The same flick, once on a child that leaves the adjustment alone and once on the stack an
 * application really has. The engine drives the adjustment and reads it back to notice a scroll from
 * outside; a GtkListView's per-allocation anchor arithmetic lands up to ~2 px off every frame, which
 * used to read as that outside scroll and cut the coast after two frames: 78 px of 444 on the
 * device, where libspongy coasted 438 (docs/plan/v2/p72-scroll-stutter.md).
 *
 * Each coast is compared with the curve's distance for the velocity its own release handed over:
 * the two runs are timed by the wall clock and hand over different velocities. Before the fix the
 * list view reached 35% of what the curve allows. */
static void
test_fling_coasts_on_a_list_view (void)
{
  Fixture f;
  double  box_coast, view_coast, box_want, view_want;

  fixture_init (&f, FALSE);
  inject ("fling");
  settle (&f);
  box_want = curve_distance (released_velocity (&f));
  box_coast = gtk_adjustment_get_value (f.vadj) - DRAGGED;
  gtk_window_destroy (GTK_WINDOW (f.window));

  fixture_init_child (&f, FALSE, make_clamped_list_view ());
  inject ("fling");
  settle (&f);
  view_want = curve_distance (released_velocity (&f));
  view_coast = gtk_adjustment_get_value (f.vadj) - DRAGGED;
  g_test_message ("list box %.1f of %.1f px, list view %.1f of %.1f px",
                  box_coast, box_want, view_coast, view_want);
  g_assert_cmpfloat (box_coast, >, box_want * 0.8);
  g_assert_cmpfloat (view_coast, >, view_want * 0.8);
  g_assert_cmpfloat (displacement (&f), ==, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

typedef struct
{
  Fixture *f;
  GArray  *values;
  GArray  *motions;
} Frames;

static void
record_frame (GdkFrameClock *clock G_GNUC_UNUSED,
              Frames              *frames)
{
  double value = gtk_adjustment_get_value (frames->f->vadj);
  int    motion = priel_scroll_view_get_motion (frames->f->view, GTK_ORIENTATION_VERTICAL);

  g_array_append_val (frames->values, value);
  g_array_append_val (frames->motions, motion);
}

/* The coast starts where the finger left: the frame after the lift already moves by what the curve
 * covers in one frame. The curve's clock used to start at that frame's own time, so it showed t = 0,
 * the content stood still for a frame between a 27 px step of the finger and a 27 px step of the
 * coast, and Pascal felt the hitch on the 6T (2026-12-10). The first frames of a coast are its
 * fastest: at the slowest velocity the injector hands over (~480 px/s) a frame is ~8 px. */
static void
test_fling_moves_on_the_first_frame (void)
{
  Fixture        f;
  Frames         frames;
  GdkFrameClock *clock;
  gulong         id;
  guint          first = 0;

  fixture_init (&f, FALSE);
  frames.f = &f;
  frames.values = g_array_new (FALSE, FALSE, sizeof (double));
  frames.motions = g_array_new (FALSE, FALSE, sizeof (int));
  clock = gtk_widget_get_frame_clock (f.window);
  id = g_signal_connect (clock, "after-paint", G_CALLBACK (record_frame), &frames);
  inject ("fling");
  settle (&f);
  g_signal_handler_disconnect (clock, id);

  for (guint i = 1; i < frames.motions->len && !first; i++)
    if (g_array_index (frames.motions, int, i) == PRIEL_SCROLL_MOTION_FLING)
      first = i;
  g_assert_cmpuint (first, >, 0);
  g_assert_cmpuint (first + 3, <, frames.values->len);
  for (guint i = first; i < first + 3; i++) {
    double step = g_array_index (frames.values, double, i) - g_array_index (frames.values, double, i - 1);

    g_test_message ("coast frame %u: %+.1f px (handed %.0f px/s)", i - first, step, released_velocity (&f));
    g_assert_cmpfloat (step, >, 4);
  }
  g_array_unref (frames.values);
  g_array_unref (frames.motions);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

static void
test_wind_up_does_not_add (void)
{
  Fixture f;
  double  single, twice, v1, v2;

  fixture_init (&f, FALSE);
  inject ("fling");
  settle (&f);
  single = gtk_adjustment_get_value (f.vadj);
  v1 = released_velocity (&f);
  gtk_window_destroy (GTK_WINDOW (f.window));

  fixture_init (&f, FALSE);
  inject ("fling-wind-up");
  settle (&f);
  twice = gtk_adjustment_get_value (f.vadj);
  v2 = released_velocity (&f);
  g_test_message ("single %.1f (%.0f px/s), twice %.1f (%.0f px/s)", single, v1, twice, v2);
  /* The second flick lands on the coast of the first and stands alone: no flywheel. Both drags,
   * the part of the first coast that ran before the catch (under half of it), and the second flick's
   * own coast. A flywheel would add the first's velocity to the second's. */
  g_assert_cmpfloat (twice, <, 2 * DRAGGED + 0.5 * curve_distance (v1) + curve_distance (v2));
  g_assert_cmpfloat (displacement (&f), ==, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

static void
test_sideways_is_not_the_views (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  inject ("flick");
  settle (&f);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 0);
  g_assert_cmpfloat (displacement (&f), ==, 0);
  g_assert_cmpint (priel_scroll_view_get_motion (f.view, GTK_ORIENTATION_VERTICAL), ==, PRIEL_SCROLL_MOTION_NONE);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

static void
test_pull_at_top_arms_the_refresh (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  inject ("pull-144px");
  for (int i = 0; i < 300 && priel_refresh_view_get_animating (PRIEL_REFRESH_VIEW (f.refresh)); i++)
    spin (10);
  g_assert_cmpuint (f.requests, ==, 1);
  g_assert_cmpfloat (displacement (&f), ==, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

static void
test_pull_with_refresh_off_stretches_the_band (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  priel_refresh_view_set_enabled (PRIEL_REFRESH_VIEW (f.refresh), FALSE);
  inject ("pull-144px");
  settle (&f);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 0);
  g_assert_cmpfloat (displacement (&f), ==, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

/* end-of-content.md E8: a fling that reaches the top of a refreshable list bounces and arms nothing. */
static void
test_fling_bounce_at_top_never_arms (void)
{
  Fixture  f;
  double   peak = 0;
  gboolean reached = FALSE;

  fixture_init (&f, TRUE);
  gtk_adjustment_set_value (f.vadj, 150);
  spin (100);
  /* A finger velocity downwards moves the content towards its top. */
  priel_scroll_view_start_fling (f.view, GTK_ORIENTATION_VERTICAL, 4000);
  for (int i = 0; i < 200; i++) {
    peak = MAX (peak, fabs (displacement (&f)));
    reached |= gtk_adjustment_get_value (f.vadj) == 0;
    g_assert_cmpint (priel_refresh_view_get_gap (PRIEL_REFRESH_VIEW (f.refresh)), ==, 0);
    spin (4);
  }
  g_assert_true (reached);
  g_assert_cmpfloat (peak, >, 1);
  g_assert_cmpfloat (displacement (&f), ==, 0);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 0);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_false (priel_refresh_view_get_refreshing (PRIEL_REFRESH_VIEW (f.refresh)));
  g_assert_cmpint (priel_refresh_view_get_gap (PRIEL_REFRESH_VIEW (f.refresh)), ==, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

/* Replays samples written here: "t_ms x y id" a line. */
static void
inject_samples (GString *samples)
{
  char   *path = NULL;
  GError *error = NULL;
  int     fd = g_file_open_tmp ("priel-XXXXXX.trace", &path, &error);

  g_assert_no_error (error);
  close (fd);
  g_file_set_contents (path, samples->str, (gssize) samples->len, &error);
  g_assert_no_error (error);
  priel_test_inject_trace (path, 1000);
  g_unlink (path);
  g_free (path);
  g_string_free (samples, TRUE);
}

/* One touch from Y0 to Y1 between two times, a sample every 8 ms, without the down and the up. */
static void
stroke (GString *samples, int from_ms, int to_ms, double y0, double y1)
{
  for (int t = from_ms; t <= to_ms; t += 8)
    g_string_append_printf (samples, "%d 180 %d 0\n", t, (int) (y0 + (y1 - y0) * (t - from_ms) / MAX (1, to_ms - from_ms)));
}

/* A second finger that taps before the first has moved. GTK ends a one-finger gesture while the
 * second is down and begins it again when that lifts. */
static void
test_second_finger_leaves_the_first (void)
{
  Fixture  f;
  GString *samples = g_string_new ("0 180 600 0\n40 300 300 1\n");

  fixture_init (&f, FALSE);
  stroke (samples, 48, 152, 600, 600);
  g_string_append (samples, "160 300 300 1\n");
  stroke (samples, 168, 448, 600, 320);
  stroke (samples, 456, 640, 320, 320);
  inject_samples (samples);
  settle (&f);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, 200);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

typedef struct
{
  GtkAdjustment *adj;
  double         value, rest;
  guint          still;
} Rest;

/* Notes where the content stood still for the last time, 300 ms or more. */
static gboolean
note_rest (gpointer data)
{
  Rest  *r = data;
  double value = gtk_adjustment_get_value (r->adj);

  r->still = fabs (value - r->value) < 1 ? r->still + 1 : 0;
  r->value = value;
  if (r->still == 30 && r->rest < 1)
    r->rest = value > 1 ? value : 0;
  return G_SOURCE_CONTINUE;
}

/* A finger that catches a coasting list and rests on it still holds it. */
static void
test_held_catch_still_drags (void)
{
  Fixture  f;
  GString *samples = g_string_new (NULL);
  Rest     rest = { 0 };
  guint    id;

  fixture_init (&f, FALSE);
  rest.adj = f.vadj;
  id = g_timeout_add (10, note_rest, &rest);
  stroke (samples, 0, 96, 650, 350);
  for (int t = 300; t <= 1600; t += 8)
    g_string_append_printf (samples, "%d 180 %d 1\n", t, t < 1108 ? 600 : t < 1400 ? 600 - (t - 1108) * 200 / 292
                                                                                   : 400);
  inject_samples (samples);
  g_source_remove (id);
  settle (&f);
  g_test_message ("rest at %.0f, end at %.0f", rest.rest, gtk_adjustment_get_value (f.vadj));
  g_assert_cmpfloat (rest.rest, >, 50);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj) - rest.rest, >, 150);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

static GtkStringList *
strings_of (PrielScrollView *view)
{
  GtkWidget         *list = adw_clamp_scrollable_get_child (ADW_CLAMP_SCROLLABLE (priel_scroll_view_get_child (view)));
  GtkSelectionModel *model = gtk_list_view_get_model (GTK_LIST_VIEW (list));

  return GTK_STRING_LIST (gtk_no_selection_get_model (GTK_NO_SELECTION (model)));
}

/* Older messages arrive above while the finger holds the list. */
static gboolean
insert_above (gpointer data)
{
  Fixture    *f = data;
  const char *rows[] = { "Row", "Row", "Row", "Row", "Row", "Row", "Row", "Row", "Row", "Row", NULL };

  if (gtk_adjustment_get_value (f->vadj) < 1060)
    return G_SOURCE_CONTINUE;
  gtk_string_list_splice (strings_of (f->view), 0, 0, rows);
  return G_SOURCE_REMOVE;
}

static void
test_drag_follows_a_reanchor (void)
{
  Fixture  f;
  GString *samples = g_string_new (NULL);
  double   row, start;

  fixture_init_child (&f, FALSE, make_clamped_list_view ());
  row = gtk_adjustment_get_upper (f.vadj) / 400;
  gtk_adjustment_set_value (f.vadj, 1000);
  spin (200);
  start = gtk_adjustment_get_value (f.vadj);
  g_timeout_add (5, insert_above, &f);
  stroke (samples, 0, 800, 650, 450);
  stroke (samples, 808, 1000, 450, 450);
  inject_samples (samples);
  settle (&f);
  g_test_message ("row %.1f, from %.0f to %.0f", row, start, gtk_adjustment_get_value (f.vadj));
  /* 200 px of finger, 16 swallowed, and the ten rows above. */
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, start + 160 + 10 * row);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), <, start + 220 + 10 * row);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/scroll-view/drag-scrolls", test_drag_scrolls);
  g_test_add_func ("/scroll-view/fling-coasts-after-the-lift", test_fling_coasts_after_the_lift);
  g_test_add_func ("/scroll-view/fling-coasts-on-a-list-view", test_fling_coasts_on_a_list_view);
  g_test_add_func ("/scroll-view/fling-moves-on-the-first-frame", test_fling_moves_on_the_first_frame);
  g_test_add_func ("/scroll-view/wind-up-stands-alone", test_wind_up_does_not_add);
  g_test_add_func ("/scroll-view/sideways-is-not-the-views", test_sideways_is_not_the_views);
  g_test_add_func ("/scroll-view/pull-at-top-arms-the-refresh", test_pull_at_top_arms_the_refresh);
  g_test_add_func ("/scroll-view/fling-bounce-at-top-never-arms", test_fling_bounce_at_top_never_arms);
  g_test_add_func ("/scroll-view/pull-with-refresh-off-stretches-the-band", test_pull_with_refresh_off_stretches_the_band);
  g_test_add_func ("/scroll-view/second-finger-leaves-the-first", test_second_finger_leaves_the_first);
  g_test_add_func ("/scroll-view/held-catch-still-drags", test_held_catch_still_drags);
  g_test_add_func ("/scroll-view/drag-follows-a-reanchor", test_drag_follows_a_reanchor);
  return g_test_run ();
}
