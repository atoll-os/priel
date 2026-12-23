/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielSwipeBin in a list, fed by touch injected through the private compositor (bench/inject):
 * the traces of docs/design/swipe-bin.md "The gesture". A slow drag past the arm distance
 * commits, one pixel short cancels, a vertical drag scrolls the list, a drag towards a side
 * without an action moves nothing. */

#include <adwaita.h>
#include <priel.h>

#include "priel-swipe-bin-private.h"
#include "priel-test-log.h"
#include "priel-test-inject.h"

#define ROWS 30
/* The traces claim at 16 px (gtk-dnd-drag-threshold) and the offset counts from the claim. */
#define CLAIM 16
#define ARM_360 126

typedef struct
{
  GtkWidget         *window;
  GtkWidget         *list;
  GtkWidget         *scrolled;
  GtkAdjustment     *vadj;
  AdwNavigationView *nav;
  AdwNavigationPage *top;
  PrielSwipeBin     *bins[ROWS];
  guint              started;
  guint              ended;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
on_start (GSimpleAction *a G_GNUC_UNUSED, GVariant *p G_GNUC_UNUSED, gpointer data)
{
  ((Fixture *) data)->started++;
}

static void
on_end (GSimpleAction *a G_GNUC_UNUSED, GVariant *p G_GNUC_UNUSED, gpointer data)
{
  ((Fixture *) data)->ended++;
}

typedef enum {
  PAGE_FLAT,   /* no navigation view */
  PAGE_ROOT,   /* the list is the only page: nothing to pop */
  PAGE_PUSHED, /* the list is a page above a root: it can pop */
} PageKind;

static void
fixture_init_page (Fixture *f,
                   gboolean has_start,
                   PageKind kind,
                   gboolean rtl)
{
  GSimpleActionGroup *group = g_simple_action_group_new ();
  GSimpleAction      *sa = g_simple_action_new ("start", NULL);
  GSimpleAction      *ea = g_simple_action_new ("end", NULL);

  memset (f, 0, sizeof *f);
  gtk_widget_set_default_direction (rtl ? GTK_TEXT_DIR_RTL : GTK_TEXT_DIR_LTR);
  g_object_set (gtk_settings_get_default (), "gtk-dnd-drag-threshold", CLAIM, "gtk-enable-animations", TRUE, NULL);
  g_signal_connect (sa, "activate", G_CALLBACK (on_start), f);
  g_signal_connect (ea, "activate", G_CALLBACK (on_end), f);
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (sa));
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (ea));
  g_object_unref (sa);
  g_object_unref (ea);

  f->list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (f->list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (f->list, "flush-rows");
  for (int i = 0; i < ROWS; i++) {
    GtkWidget        *content = gtk_label_new ("Row");
    PrielSwipeAction *start = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Mark as Read",
                                            "icon-name", "mail-read-symbolic", "action-name", "test.start", NULL);
    PrielSwipeAction *end = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Delete", "icon-name", "user-trash-symbolic",
                                          "action-name", "test.end", "role", PRIEL_SWIPE_ROLE_DESTRUCTIVE,
                                          "dismisses", TRUE, NULL);

    gtk_widget_set_size_request (content, -1, 75);
    f->bins[i] = PRIEL_SWIPE_BIN (g_object_new (PRIEL_TYPE_SWIPE_BIN, "child", content,
                                                "start-action", has_start ? start : NULL,
                                                "end-action", end, NULL));
    gtk_list_box_append (GTK_LIST_BOX (f->list), GTK_WIDGET (f->bins[i]));
    g_object_unref (start);
    g_object_unref (end);
  }
  f->scrolled = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (f->scrolled), f->list);
  gtk_widget_set_vexpand (f->scrolled, TRUE);
  /* The fullscreen surface of the headless run is wider than the traces' 360 px, and the arm
   * distance is 35 % of the bin's width. */
  gtk_widget_set_halign (f->scrolled, GTK_ALIGN_START);
  gtk_widget_set_size_request (f->scrolled, 360, -1);
  f->vadj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (f->scrolled));

  f->window = gtk_window_new ();
  gtk_widget_insert_action_group (f->window, "test", G_ACTION_GROUP (group));
  g_object_unref (group);
  if (kind != PAGE_FLAT) {
    f->nav = ADW_NAVIGATION_VIEW (adw_navigation_view_new ());
    f->top = adw_navigation_page_new (f->scrolled, "Top");
    if (kind == PAGE_PUSHED) {
      adw_navigation_view_add (f->nav, adw_navigation_page_new (gtk_label_new ("Root"), "Root"));
      adw_navigation_view_push (f->nav, f->top);
    } else {
      adw_navigation_view_add (f->nav, f->top);
    }
    gtk_widget_set_halign (GTK_WIDGET (f->nav), GTK_ALIGN_START);
    gtk_widget_set_size_request (GTK_WIDGET (f->nav), 360, -1);
    gtk_window_set_child (GTK_WINDOW (f->window), GTK_WIDGET (f->nav));
  } else {
    gtk_window_set_child (GTK_WINDOW (f->window), f->scrolled);
  }
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (f->list) && gtk_widget_get_width (f->list) > 0); i++)
    spin (10);
  spin (300);
}

static void
fixture_init_full (Fixture *f,
                   gboolean has_start,
                   gboolean pushed)
{
  fixture_init_page (f, has_start, pushed ? PAGE_PUSHED : PAGE_FLAT, FALSE);
}

static void
fixture_init (Fixture *f,
              gboolean has_start)
{
  fixture_init_full (f, has_start, FALSE);
}

/* Where the navigation view's left edge is on the surface: in RTL its START alignment puts the
 * 360 px view against the right edge of the wider surface, and a trace is in surface pixels. */
static int
nav_left (Fixture *f)
{
  graphene_point_t p;

  g_assert_true (gtk_widget_compute_point (GTK_WIDGET (f->nav), f->window, &GRAPHENE_POINT_INIT (0, 0), &p));
  return (int) p.x;
}

static void
fixture_done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
  gtk_widget_set_default_direction (GTK_TEXT_DIR_LTR);
}

static void
inject_path (const char *path)
{
  priel_test_inject_trace (path, 1500);
}

static void
inject (const char *name)
{
  char *trace = g_strdup_printf ("%s.trace", name);
  char *path = g_build_filename (TRACE_DIR, trace, NULL);

  inject_path (path);
  g_free (path);
  g_free (trace);
}

/* A drag at 100 px/s that stops and rests: the release is slower than a flick, so only the
 * distance decides. It starts at X0 and goes right for a positive DISPLACEMENT, left for a
 * negative one. */
static void
inject_slow_from (int x0,
                  int displacement)
{
  GString *s = g_string_new ("# surface 360x740\n# format t_ms x y [touch_id]\n");
  char    *path = g_build_filename (g_get_tmp_dir (), "priel-swipe-bin-slow.trace", NULL);
  int      t = 0;

  for (int d = 0; d <= abs (displacement); d++, t += 10)
    g_string_append_printf (s, "%d %d 400\n", t, x0 + (displacement < 0 ? -d : d));
  for (int i = 0; i < 10; i++, t += 10)
    g_string_append_printf (s, "%d %d 400\n", t, x0 + displacement);
  g_assert_true (g_file_set_contents (path, s->str, -1, NULL));
  inject_path (path);
  g_free (path);
  g_string_free (s, TRUE);
}

/* A jerk of the thumb: 50 px in 80 ms, let go of at full speed and well before the arm distance. The
 * recorded flick.trace goes 200 px, which is past it. */
static void
inject_jerk (void)
{
  GString *s = g_string_new ("# surface 360x740\n# format t_ms x y [touch_id]\n");
  char    *path = g_build_filename (g_get_tmp_dir (), "priel-swipe-bin-jerk.trace", NULL);

  for (int i = 0; i <= 10; i++)
    g_string_append_printf (s, "%d %d 400\n", i * 8, 80 + i * 5);
  g_assert_true (g_file_set_contents (path, s->str, -1, NULL));
  inject_path (path);
  g_free (path);
  g_string_free (s, TRUE);
}

static void
inject_slow (int displacement)
{
  inject_slow_from (40, displacement);
}

static void
settle (Fixture *f)
{
  for (int i = 0; i < 300; i++) {
    gboolean busy = FALSE;

    for (int r = 0; r < ROWS; r++)
      busy |= priel_swipe_bin_get_phase (f->bins[r]) != PRIEL_SWIPE_PHASE_REST;
    if (!busy)
      break;
    spin (10);
  }
  spin (100);
}

static void
assert_all_at_rest (Fixture *f)
{
  for (int r = 0; r < ROWS; r++) {
    g_assert_cmpint (priel_swipe_bin_get_phase (f->bins[r]), ==, PRIEL_SWIPE_PHASE_REST);
    g_assert_cmpint (priel_swipe_bin_get_offset (f->bins[r]), ==, 0);
  }
}

static void
test_slow_drag_past_arm_commits (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  inject ("slow-drag");
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  g_assert_cmpuint (f.ended, ==, 0);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

static void
test_flick_commits_before_arm (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  inject_jerk ();
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  fixture_done (&f);
}

/* #27: a jerk of the thumb does not start an action that asks for the distance; going the way does. */
static void
test_flick_short_of_a_required_distance (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  for (int r = 0; r < ROWS; r++)
    priel_swipe_action_set_requires_distance (priel_swipe_bin_get_start_action (f.bins[r]), TRUE);
  inject_jerk ();
  settle (&f);
  g_assert_cmpuint (f.started, ==, 0);
  assert_all_at_rest (&f);
  inject_slow (CLAIM + ARM_360);
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  fixture_done (&f);
}

static void
test_arm_distance_commits (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  inject_slow (CLAIM + ARM_360);
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  fixture_done (&f);
}

static void
test_one_pixel_short_cancels (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  inject_slow (CLAIM + ARM_360 - 1);
  settle (&f);
  g_assert_cmpuint (f.started, ==, 0);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

static void
test_reversal_ends_where_the_finger_ends (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  inject ("reversal");
  settle (&f);
  /* 50 px at the lift, below the arm distance, slower than a flick: a cancel. */
  g_assert_cmpuint (f.started, ==, 0);
  g_assert_cmpuint (f.ended, ==, 0);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

static void
test_vertical_drag_scrolls (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  inject ("vertical-scroll");
  g_assert_cmpuint (f.started + f.ended, ==, 0);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, 50);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

static void
test_side_without_action_moves_nothing (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  inject ("slow-drag");
  settle (&f);
  g_assert_cmpuint (f.started + f.ended, ==, 0);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

/* Decision 0001, rule 2, on a pushed page: the row claims inside its bounds. */
static void
test_pushed_row_swipe_opens_and_page_stays (void)
{
  Fixture f;

  fixture_init_full (&f, TRUE, TRUE);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) == f.top);
  inject_slow_from (80, CLAIM + ARM_360);
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) == f.top);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

/* ... and the strip along the navigation view's leading edge is the back swipe's. */
static void
test_pushed_edge_swipe_pops_and_row_stays (void)
{
  Fixture f;

  fixture_init_full (&f, TRUE, TRUE);
  /* The pop takes the page and its rows out of the tree: keep one to see that it never moved. */
  PrielSwipeBin *row = g_object_ref (f.bins[0]);

  inject_slow_from (10, CLAIM + ARM_360 + 60);
  spin (600);
  g_assert_cmpuint (f.started, ==, 0);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) != f.top);
  g_assert_cmpint (priel_swipe_bin_get_phase (row), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpint (priel_swipe_bin_get_offset (row), ==, 0);
  g_object_unref (row);
  fixture_done (&f);
}

/* Rule 2 on a root page: nothing to pop, so the leading strip is the row's like the rest. */
static void
test_root_edge_swipe_opens_row (void)
{
  Fixture f;

  fixture_init_page (&f, TRUE, PAGE_ROOT, FALSE);
  inject_slow_from (10, CLAIM + ARM_360);
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) == f.top);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

/* Rule 2 mirrored: the leading edge is the right one and the start side opens leftwards. */
static void
test_rtl_pushed_row_swipe_opens_and_page_stays (void)
{
  Fixture f;

  fixture_init_page (&f, TRUE, PAGE_PUSHED, TRUE);
  inject_slow_from (nav_left (&f) + 360 - 80, -(CLAIM + ARM_360));
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) == f.top);
  assert_all_at_rest (&f);
  fixture_done (&f);
}

static void
test_rtl_pushed_edge_swipe_pops_and_row_stays (void)
{
  Fixture f;

  fixture_init_page (&f, TRUE, PAGE_PUSHED, TRUE);
  PrielSwipeBin *row = g_object_ref (f.bins[0]);

  inject_slow_from (nav_left (&f) + 360 - 10, -(CLAIM + ARM_360 + 60));
  spin (600);
  g_assert_cmpuint (f.started, ==, 0);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) != f.top);
  g_assert_cmpint (priel_swipe_bin_get_phase (row), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpint (priel_swipe_bin_get_offset (row), ==, 0);
  g_object_unref (row);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/swipe-bin/slow-drag-past-arm-commits", test_slow_drag_past_arm_commits);
  g_test_add_func ("/swipe-bin/flick-commits-before-arm", test_flick_commits_before_arm);
  g_test_add_func ("/swipe-bin/flick-short-of-a-required-distance", test_flick_short_of_a_required_distance);
  g_test_add_func ("/swipe-bin/arm-distance-commits", test_arm_distance_commits);
  g_test_add_func ("/swipe-bin/one-pixel-short-cancels", test_one_pixel_short_cancels);
  g_test_add_func ("/swipe-bin/reversal-ends-where-the-finger-ends", test_reversal_ends_where_the_finger_ends);
  g_test_add_func ("/swipe-bin/vertical-drag-scrolls", test_vertical_drag_scrolls);
  g_test_add_func ("/swipe-bin/side-without-action-moves-nothing", test_side_without_action_moves_nothing);
  g_test_add_func ("/swipe-bin/pushed-row-swipe-opens-and-page-stays", test_pushed_row_swipe_opens_and_page_stays);
  g_test_add_func ("/swipe-bin/pushed-edge-swipe-pops-and-row-stays", test_pushed_edge_swipe_pops_and_row_stays);
  g_test_add_func ("/swipe-bin/root-edge-swipe-opens-row", test_root_edge_swipe_opens_row);
  g_test_add_func ("/swipe-bin/rtl-pushed-row-swipe-opens-and-page-stays", test_rtl_pushed_row_swipe_opens_and_page_stays);
  g_test_add_func ("/swipe-bin/rtl-pushed-edge-swipe-pops-and-row-stays", test_rtl_pushed_edge_swipe_pops_and_row_stays);
  return g_test_run ();
}
