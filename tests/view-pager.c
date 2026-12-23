/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielViewPager on touch and mouse injected through the private compositor (bench/inject): the
 * gesture of docs/design/view-pager.md and the vectors V15 and V21 to V25 of
 * docs/design/touch-arbitration.md. A two-finger scroll goes through the tracker's seam, which the
 * injector cannot do sideways. */

#include <adwaita.h>
#include <priel.h>

#include "ebb-swipe-tracker-private.h"
#include "priel-swipe-bin-private.h"
#include "priel-test-inject.h"
#include "priel-test-log.h"
#include "priel-view-pager-private.h"

#define CLAIM 16
#define ARM_360 126
#define ROWS 30

typedef enum {
  KIND_PLAIN,      /* a scrolling list of labels */
  KIND_ROWS_START, /* rows with a start and an end action */
  KIND_ROWS_NOSTART,
  KIND_HSCROLL,
} Kind;

typedef struct
{
  GtkWidget         *window;
  GtkWidget         *box;
  PrielViewPager    *pager;
  AdwViewStack      *stack;
  GtkWidget         *pages[3];
  GtkWidget         *lists[3];
  GtkAdjustment     *vadj;
  GtkAdjustment     *hadj;
  AdwNavigationView *nav;
  AdwNavigationPage *pushed;
  guint              started;
  guint              changes;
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
on_changed (GObject *o G_GNUC_UNUSED, GParamSpec *p G_GNUC_UNUSED, gpointer data)
{
  ((Fixture *) data)->changes++;
}

static GtkWidget *
make_page (Fixture *f,
           Kind     kind,
           int      index)
{
  GtkWidget *list = gtk_list_box_new ();
  GtkWidget *scrolled;

  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (list, "flush-rows");

  if (kind == KIND_HSCROLL) {
    GtkWidget *wide = gtk_label_new ("A strip that is wider than the page");
    GtkWidget *view = priel_scroll_view_new ();

    gtk_widget_set_size_request (wide, 1000, 200);
    priel_scroll_view_set_hscrollbar_policy (PRIEL_SCROLL_VIEW (view), GTK_POLICY_AUTOMATIC);
    priel_scroll_view_set_vscrollbar_policy (PRIEL_SCROLL_VIEW (view), GTK_POLICY_NEVER);
    priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (view), wide);
    gtk_widget_set_vexpand (view, TRUE);
    f->hadj = priel_scroll_view_get_hadjustment (PRIEL_SCROLL_VIEW (view));
    f->lists[index] = view;
    return view;
  }

  for (int i = 0; i < ROWS; i++) {
    GtkWidget *content = gtk_label_new ("Row");
    GtkWidget *row;

    gtk_widget_set_size_request (content, -1, 75);
    if (kind == KIND_PLAIN) {
      row = content;
    } else {
      PrielSwipeAction *start = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Mark as Read",
                                              "icon-name", "mail-read-symbolic", "action-name", "test.start", NULL);
      PrielSwipeAction *end = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Delete",
                                            "icon-name", "user-trash-symbolic", "action-name", "test.end",
                                            "role", PRIEL_SWIPE_ROLE_DESTRUCTIVE, "dismisses", TRUE, NULL);

      row = g_object_new (PRIEL_TYPE_SWIPE_BIN, "child", content,
                          "start-action", kind == KIND_ROWS_START ? start : NULL,
                          "end-action", end, NULL);
      g_object_unref (start);
      g_object_unref (end);
    }
    gtk_list_box_append (GTK_LIST_BOX (list), row);
  }
  scrolled = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), list);
  gtk_widget_set_vexpand (scrolled, TRUE);
  if (index == 1)
    f->vadj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scrolled));
  f->lists[index] = list;
  return scrolled;
}

/* The middle page has KIND. nav: 1 puts the pager on a pushed page. */
static void
fixture_init (Fixture *f,
              Kind     kind,
              gboolean nav,
              int      start_index,
              gboolean mouse)
{
  GSimpleActionGroup      *group = g_simple_action_group_new ();
  GSimpleAction           *sa = g_simple_action_new ("start", NULL);
  GSimpleAction           *ea = g_simple_action_new ("end", NULL);
  GtkWidget               *content;
  static const char *const names[] = { "a", "b", "c" };

  memset (f, 0, sizeof *f);
  g_object_set (gtk_settings_get_default (), "gtk-dnd-drag-threshold", CLAIM, "gtk-enable-animations", TRUE,
                "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  g_signal_connect (sa, "activate", G_CALLBACK (on_start), f);
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (sa));
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (ea));
  g_object_unref (sa);
  g_object_unref (ea);

  f->stack = ADW_VIEW_STACK (adw_view_stack_new ());
  for (int i = 0; i < 3; i++) {
    f->pages[i] = make_page (f, i == 1 ? kind : KIND_PLAIN, i);
    adw_view_stack_add_titled (f->stack, f->pages[i], names[i], names[i]);
  }
  adw_view_stack_set_visible_child (f->stack, f->pages[start_index]);
  g_signal_connect (f->stack, "notify::visible-child", G_CALLBACK (on_changed), f);

  f->pager = PRIEL_VIEW_PAGER (priel_view_pager_new ());
  priel_view_pager_set_stack (f->pager, f->stack);
  priel_view_pager_set_allow_mouse_drag (f->pager, mouse);

  f->box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_append (GTK_BOX (f->box), GTK_WIDGET (f->pager));
  gtk_widget_set_vexpand (GTK_WIDGET (f->pager), TRUE);
  /* The traces are written for 360 px. */
  gtk_widget_set_halign (f->box, GTK_ALIGN_START);
  gtk_widget_set_size_request (f->box, 360, -1);

  if (nav) {
    AdwNavigationPage *root = adw_navigation_page_new (gtk_label_new ("Root"), "Root");

    f->nav = ADW_NAVIGATION_VIEW (adw_navigation_view_new ());
    adw_navigation_view_add (f->nav, root);
    f->pushed = adw_navigation_page_new (f->box, "Pushed");
    adw_navigation_view_push (f->nav, f->pushed);
    content = GTK_WIDGET (f->nav);
  } else {
    content = f->box;
  }

  f->window = gtk_window_new ();
  gtk_widget_insert_action_group (f->window, "test", G_ACTION_GROUP (group));
  g_object_unref (group);
  gtk_window_set_child (GTK_WINDOW (f->window), content);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (f->pager)) &&
                               gtk_widget_get_width (GTK_WIDGET (f->pager)) > 0);
       i++)
    spin (10);
  spin (500);
  f->changes = 0;
  if (f->hadj)
    gtk_adjustment_set_value (f->hadj, gtk_adjustment_get_upper (f->hadj) - gtk_adjustment_get_page_size (f->hadj));
  spin (100);
}

static void
fixture_done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
}

static void
settle (Fixture *f)
{
  for (int i = 0; i < 300 && priel_view_pager_get_phase (f->pager) != PRIEL_VIEW_PHASE_REST; i++)
    spin (10);
  spin (150);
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

/* A drag along x at 100 px/s that stops and rests, so that only the distance decides. */
static void
inject_slow (int from,
             int to)
{
  GString *s = g_string_new ("# surface 360x740\n# format t_ms x y [touch_id]\n");
  char    *path = g_build_filename (g_get_tmp_dir (), "priel-view-pager-slow.trace", NULL);
  int      step = to > from ? 1 : -1, t = 0;

  for (int x = from; x != to + step; x += step, t += 10)
    g_string_append_printf (s, "%d %d 400\n", t, x);
  for (int i = 0; i < 10; i++, t += 10)
    g_string_append_printf (s, "%d %d 400\n", t, to);
  {
    GError *error = NULL;

    g_file_set_contents (path, s->str, -1, &error);
    g_assert_no_error (error);
  }
  inject_path (path);
  g_free (path);
  g_string_free (s, TRUE);
}

/* Towards the page after: the finger goes left. */
static void
drag_after (int travel)
{
  inject_slow (320, 320 - travel);
}

static GtkWidget *
visible (Fixture *f)
{
  return adw_view_stack_get_visible_child (f->stack);
}

static void
assert_rows_at_rest (Fixture *f,
                     int      index)
{
  for (int r = 0; r < ROWS; r++) {
    GtkListBoxRow *row = gtk_list_box_get_row_at_index (GTK_LIST_BOX (f->lists[index]), r);
    GtkWidget     *bin = row ? gtk_list_box_row_get_child (row) : NULL;

    if (PRIEL_IS_SWIPE_BIN (bin)) {
      g_assert_cmpint (priel_swipe_bin_get_phase (PRIEL_SWIPE_BIN (bin)), ==, PRIEL_SWIPE_PHASE_REST);
      g_assert_cmpint (priel_swipe_bin_get_offset (PRIEL_SWIPE_BIN (bin)), ==, 0);
    }
  }
}

static void
assert_at_rest (Fixture *f)
{
  g_assert_cmpint (priel_view_pager_get_phase (f->pager), ==, PRIEL_VIEW_PHASE_REST);
  g_assert_cmpint (priel_view_pager_get_offset (f->pager), ==, 0);
}

static void
test_drag_past_distance_turns (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, FALSE);
  drag_after (CLAIM + ARM_360);
  settle (&f);
  g_assert_true (visible (&f) == f.pages[2]);
  assert_at_rest (&f);
  fixture_done (&f);
}

static void
test_one_pixel_short_returns (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, FALSE);
  drag_after (CLAIM + ARM_360 - 1);
  settle (&f);
  g_assert_true (visible (&f) == f.pages[1]);
  g_assert_cmpuint (f.changes, ==, 0);
  assert_at_rest (&f);
  fixture_done (&f);
}

static void
test_drag_before_turns (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, FALSE);
  inject ("slow-drag");
  settle (&f);
  g_assert_true (visible (&f) == f.pages[0]);
  assert_at_rest (&f);
  fixture_done (&f);
}

static void
test_flick_commits (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, FALSE);
  inject ("flick");
  settle (&f);
  g_assert_true (visible (&f) == f.pages[0]);
  fixture_done (&f);
}

static void
test_first_page_moves_nothing (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 0, FALSE);
  inject ("slow-drag");
  settle (&f);
  g_assert_true (visible (&f) == f.pages[0]);
  g_assert_cmpuint (f.changes, ==, 0);
  assert_at_rest (&f);
  fixture_done (&f);
}

static void
test_last_page_moves_nothing (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 2, FALSE);
  drag_after (240);
  settle (&f);
  g_assert_true (visible (&f) == f.pages[2]);
  assert_at_rest (&f);
  fixture_done (&f);
}

static void
test_vertical_drag_scrolls (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, FALSE);
  inject ("vertical-scroll");
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, 50);
  g_assert_true (visible (&f) == f.pages[1]);
  assert_at_rest (&f);
  fixture_done (&f);
}

/* V15 */
static void
test_v15_inner_scroll_view_keeps_the_drag (void)
{
  Fixture f;

  fixture_init (&f, KIND_HSCROLL, FALSE, 1, FALSE);
  inject_slow (300, 60);
  settle (&f);
  g_assert_true (visible (&f) == f.pages[1]);
  g_assert_cmpuint (f.changes, ==, 0);
  assert_at_rest (&f);
  fixture_done (&f);
}

/* V21 */
static void
test_v21_row_without_start_action_is_paged (void)
{
  Fixture f;

  fixture_init (&f, KIND_ROWS_NOSTART, FALSE, 1, FALSE);
  inject ("slow-drag");
  settle (&f);
  g_assert_true (visible (&f) == f.pages[0]);
  assert_rows_at_rest (&f, 1);
  fixture_done (&f);
}

/* V22 */
static void
test_v22_row_with_start_action_owns_it (void)
{
  Fixture f;

  fixture_init (&f, KIND_ROWS_START, FALSE, 1, FALSE);
  inject ("slow-drag");
  settle (&f);
  g_assert_cmpuint (f.started, ==, 1);
  g_assert_true (visible (&f) == f.pages[1]);
  g_assert_cmpuint (f.changes, ==, 0);
  assert_at_rest (&f);
  fixture_done (&f);
}

/* V23 */
static void
test_v23_pager_before_the_back_swipe (void)
{
  Fixture f;

  fixture_init (&f, KIND_ROWS_NOSTART, TRUE, 1, FALSE);
  inject ("slow-drag");
  settle (&f);
  g_assert_true (visible (&f) == f.pages[0]);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) == f.pushed);
  assert_rows_at_rest (&f, 1);
  fixture_done (&f);
}

/* V24 */
static void
test_v24_first_page_gives_the_back_swipe (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, TRUE, 0, FALSE);
  /* The pop takes the pushed page and everything under it out of the tree. */
  g_object_ref (f.pager);
  g_object_ref (f.stack);
  inject ("slow-drag");
  spin (800);
  g_assert_true (adw_navigation_view_get_visible_page (f.nav) != f.pushed);
  g_assert_true (visible (&f) == f.pages[0]);
  g_assert_cmpuint (f.changes, ==, 0);
  g_assert_cmpint (priel_view_pager_get_phase (f.pager), ==, PRIEL_VIEW_PHASE_REST);
  g_object_unref (f.pager);
  g_object_unref (f.stack);
  fixture_done (&f);
}

/* V25 */
static void
test_v25_first_page_does_not_overshoot (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 0, FALSE);
  inject ("slow-drag");
  g_assert_cmpint (priel_view_pager_get_offset (f.pager), ==, 0);
  g_assert_true (visible (&f) == f.pages[0]);
  assert_at_rest (&f);
  fixture_done (&f);
}

static void
on_injected (GObject *source      G_GNUC_UNUSED,
             GAsyncResult *result G_GNUC_UNUSED,
             gpointer             done)
{
  *(gboolean *) done = TRUE;
}

static void
inject_args (const char *a, const char *b, const char *c, const char *d, const char *e)
{
  const char  *argv[] = { "python3", INJECT_PROGRAM, a, b, c, d, e, NULL };
  GError      *error = NULL;
  GSubprocess *proc = g_subprocess_newv (argv, G_SUBPROCESS_FLAGS_NONE, &error);
  gboolean     done = FALSE;

  g_assert_no_error (error);
  g_subprocess_wait_async (proc, NULL, on_injected, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_true (g_subprocess_get_successful (proc));
  g_object_unref (proc);
  spin (1000);
}

static void
test_mouse_drag_off_by_default (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, FALSE);
  inject_args ("--drag", "300", "400", "60", "400");
  settle (&f);
  g_assert_true (visible (&f) == f.pages[1]);
  assert_at_rest (&f);
  fixture_done (&f);
}

static void
test_allow_mouse_drag_turns (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, TRUE);
  inject_args ("--drag", "300", "400", "60", "400");
  settle (&f);
  g_assert_true (visible (&f) == f.pages[2]);
  assert_at_rest (&f);
  fixture_done (&f);
}

/* The two-finger scroll goes through the tracker's seam: the injector's scroll is vertical only. */
static void
two_finger (Fixture *f,
            double   total)
{
  EbbSwipeTracker *tracker = priel_view_pager_get_tracker (f->pager);
  double           t = 0;

  priel_view_pager_prepare_touch (f->pager);
  for (int i = 1; i <= 20; i++) {
    t += 16;
    ebb_swipe_tracker_feed_scroll (tracker, total / 20, 0, t);
  }
  ebb_swipe_tracker_feed_end (tracker, t + 400);
}

static void
test_two_finger_scroll_pages (void)
{
  Fixture f;

  fixture_init (&f, KIND_PLAIN, FALSE, 1, FALSE);
  two_finger (&f, 200);
  settle (&f);
  g_assert_true (visible (&f) == f.pages[2]);
  assert_at_rest (&f);
  fixture_done (&f);
}

/* The stack held the last references to the page and its child. */
static void
test_page_removed (void)
{
  Fixture  f;
  gpointer child;

  fixture_init (&f, KIND_PLAIN, FALSE, 0, FALSE);
  child = f.pages[2];
  g_object_add_weak_pointer (G_OBJECT (f.pages[2]), &child);
  adw_view_stack_remove (f.stack, f.pages[2]);
  spin (50);
  g_assert_null (child);
  g_assert_true (visible (&f) == f.pages[0]);
  two_finger (&f, 200);
  settle (&f);
  g_assert_true (visible (&f) == f.pages[1]);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/view-pager/drag-past-distance-turns", test_drag_past_distance_turns);
  g_test_add_func ("/view-pager/one-pixel-short-returns", test_one_pixel_short_returns);
  g_test_add_func ("/view-pager/drag-before-turns", test_drag_before_turns);
  g_test_add_func ("/view-pager/flick-commits", test_flick_commits);
  g_test_add_func ("/view-pager/first-page-moves-nothing", test_first_page_moves_nothing);
  g_test_add_func ("/view-pager/last-page-moves-nothing", test_last_page_moves_nothing);
  g_test_add_func ("/view-pager/vertical-drag-scrolls", test_vertical_drag_scrolls);
  g_test_add_func ("/view-pager/v15-inner-scroll-view-keeps-the-drag", test_v15_inner_scroll_view_keeps_the_drag);
  g_test_add_func ("/view-pager/v21-row-without-start-action-is-paged", test_v21_row_without_start_action_is_paged);
  g_test_add_func ("/view-pager/v22-row-with-start-action-owns-it", test_v22_row_with_start_action_owns_it);
  g_test_add_func ("/view-pager/v23-pager-before-the-back-swipe", test_v23_pager_before_the_back_swipe);
  g_test_add_func ("/view-pager/v24-first-page-gives-the-back-swipe", test_v24_first_page_gives_the_back_swipe);
  g_test_add_func ("/view-pager/v25-first-page-does-not-overshoot", test_v25_first_page_does_not_overshoot);
  g_test_add_func ("/view-pager/mouse-drag-off-by-default", test_mouse_drag_off_by_default);
  g_test_add_func ("/view-pager/allow-mouse-drag-turns", test_allow_mouse_drag_turns);
  g_test_add_func ("/view-pager/two-finger-scroll-pages", test_two_finger_scroll_pages);
  g_test_add_func ("/view-pager/page-removed", test_page_removed);
  return g_test_run ();
}
