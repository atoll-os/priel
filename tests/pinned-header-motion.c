/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielPinnedHeader's motion table H1 to H12 (docs/design/pinned-header.md) through the test
 * seam: one test per row, the position driven through the vertical adjustment. Sections A to E
 * have 2, 5, 3, 6 and 4 rows: the headers lie at 0, 138, 420, 606 and 936 px, H is 42. */

#include "pinned-header-fixture.h"
#include "priel-test-log.h"
#include "priel-refresh-view-private.h"
#include "priel-scroll-view-private.h"

#define H 42

static void
expect (PinFixture *f, gboolean pinned, guint start, guint end, int offset)
{
  guint s, e;
  int   o, h;

  g_assert_cmpint (priel_pinned_header_get_pinned (f->wrapper, &s, &e, &o, &h), ==, pinned);
  if (!pinned)
    return;
  g_assert_cmpuint (s, ==, start);
  g_assert_cmpuint (e, ==, end);
  g_assert_cmpint (o, ==, offset);
  g_assert_cmpint (h, ==, H);
}

static void
test_h1_rest (void)
{
  PinFixture f;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  expect (&f, FALSE, 0, 0, 0);
  pin_spin (100);
  expect (&f, FALSE, 0, 0, 0);
  pin_fixture_finish (&f);
}

static void
test_h2_h3_h4 (void)
{
  PinFixture f;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 1);
  expect (&f, TRUE, 0, 2, 0);
  pin_scroll_to (&f, 60);
  expect (&f, TRUE, 0, 2, 0);
  pin_scroll_to (&f, 90);
  expect (&f, TRUE, 0, 2, 0);
  pin_scroll_to (&f, 0);
  expect (&f, FALSE, 0, 0, 0);
  pin_fixture_finish (&f);
}

static void
test_h5_h6_handover (void)
{
  PinFixture f;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 96);
  expect (&f, TRUE, 0, 2, 0);
  for (int v = 97; v < 138; v += 5) {
    pin_scroll_to (&f, v);
    expect (&f, TRUE, 0, 2, -(v - 96));
  }
  pin_scroll_to (&f, 138);
  expect (&f, FALSE, 0, 0, 0);
  pin_scroll_to (&f, 120);
  expect (&f, TRUE, 0, 2, -24);
  pin_scroll_to (&f, 97);
  expect (&f, TRUE, 0, 2, -1);
  pin_fixture_finish (&f);
}

static void
test_h7_jumps (void)
{
  PinFixture f;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 700);
  expect (&f, TRUE, 10, 16, 0);
  /* 1000 clamps to the end, 876: the header of E is still 60 px down, so D stays. */
  pin_scroll_to (&f, 1000);
  expect (&f, TRUE, 10, 16, 0);
  pin_scroll_to (&f, 250);
  expect (&f, TRUE, 2, 7, 0);
  pin_scroll_to (&f, 0);
  expect (&f, FALSE, 0, 0, 0);
  pin_fixture_finish (&f);
}

static void
test_h8_refresh_gap (void)
{
  PinFixture        f;
  PrielRefreshView *refresh;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  /* The refresh view allocates the wrapper lower: here by 48 px, and the viewport is the shorter. */
  gtk_widget_set_margin_top (f.scrolled, 48);
  pin_spin (100);
  expect (&f, FALSE, 0, 0, 0);
  pin_scroll_to (&f, 202);
  expect (&f, TRUE, 2, 7, 0);
  gtk_widget_set_margin_top (f.scrolled, 0);
  pin_spin (100);
  expect (&f, TRUE, 2, 7, 0);
  refresh = NULL;
  (void) refresh;
  pin_fixture_finish (&f);
}

static void
test_h9_displaced (void)
{
  PinFixture f;

  pin_use_scroll_view = TRUE;
  pin_fixture_init (&f, NULL, 0, "rich-list");
  /* Past the start: the position is the start, nothing is pinned, the pane is displaced. */
  priel_scroll_view_hold_overdrag (PRIEL_SCROLL_VIEW (f.scrolled), GTK_ORIENTATION_VERTICAL, -100);
  pin_spin (100);
  expect (&f, FALSE, 0, 0, 0);
  priel_scroll_view_release_overdrag (PRIEL_SCROLL_VIEW (f.scrolled), GTK_ORIENTATION_VERTICAL, 0);
  pin_spin (400);
  expect (&f, FALSE, 0, 0, 0);
  /* Past the end the scroll view puts the position at the end first: D is held, and the copy
   * moves with the pane because the wrapper is in it. */
  priel_scroll_view_hold_overdrag (PRIEL_SCROLL_VIEW (f.scrolled), GTK_ORIENTATION_VERTICAL, 100);
  pin_spin (100);
  expect (&f, TRUE, 10, 16, 0);
  priel_scroll_view_release_overdrag (PRIEL_SCROLL_VIEW (f.scrolled), GTK_ORIENTATION_VERTICAL, 0);
  pin_spin (400);
  expect (&f, TRUE, 10, 16, 0);
  pin_fixture_finish (&f);
  pin_use_scroll_view = FALSE;
}

typedef struct
{
  PinFixture *f;
  guint       frames;
  guint       carried;
  double      worst;
} PinTrace;

/* Per frame, after its layout and paint: where the pane stands, and what the strip took back out
 * of that. The wrapper is the scrollable child, so the pane's translation is the whole of its
 * origin; without a band that translation is the carry and nothing else. */
static void
pin_trace_after_paint (GdkFrameClock *clock G_GNUC_UNUSED,
                       PinTrace            *trace)
{
  PinFixture      *f = trace->f;
  graphene_point_t origin;
  double           carry = priel_pinned_header_get_carry (f->wrapper);

  if (!gtk_widget_compute_point (GTK_WIDGET (f->wrapper), f->scrolled, &GRAPHENE_POINT_INIT (0, 0), &origin))
    return;

  trace->frames++;
  if (carry != 0)
    trace->carried++;
  trace->worst = MAX (trace->worst, fabs (origin.y - carry));
}

/* The pinned strip holds its place against the viewport, and what the scroll view carries for the
 * list is the content's: it moves the rows under the strip, never the strip. Both are one
 * translation of one pane, so the strip has to take the carry back out -- otherwise it steps a
 * pixel up and down with every frame of the slow tail of a fling, where the carry changes most
 * (P74). A band is the viewport's and stays in: h9 leans the whole pane, strip included. */
static void
test_h13_tail_holds_the_strip (void)
{
  PinFixture f;
  PinTrace   trace = { 0 };

  pin_use_scroll_view = TRUE;
  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 202);
  expect (&f, TRUE, 2, 7, 0);

  trace.f = &f;
  g_signal_connect (gtk_widget_get_frame_clock (f.scrolled), "after-paint",
                    G_CALLBACK (pin_trace_after_paint), &trace);
  priel_scroll_view_start_fling (PRIEL_SCROLL_VIEW (f.scrolled), GTK_ORIENTATION_VERTICAL, -1610);
  for (int i = 0; i < 200; i++) {
    pin_spin (10);
    if (priel_scroll_view_get_motion (PRIEL_SCROLL_VIEW (f.scrolled), GTK_ORIENTATION_VERTICAL) ==
        PRIEL_SCROLL_MOTION_NONE)
      break;
  }
  g_signal_handlers_disconnect_by_func (gtk_widget_get_frame_clock (f.scrolled), pin_trace_after_paint, &trace);

  g_test_message ("%u frames, %u carried, strip moved by at most %.3f px", trace.frames, trace.carried, trace.worst);
  g_assert_cmpuint (trace.frames, >, 20);
  /* A run in which nothing was ever carried would hold the strip still for the wrong reason. */
  g_assert_cmpuint (trace.carried, >, trace.frames / 4);
  g_assert_cmpfloat (trace.worst, <, 0.001);

  pin_fixture_finish (&f);
  pin_use_scroll_view = FALSE;
}

static void
test_h10_focus (void)
{
  PinFixture      f;
  GtkWidget      *focus;
  graphene_rect_t bounds;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 202);
  gtk_list_view_scroll_to (f.list, 3, GTK_LIST_SCROLL_FOCUS, NULL);
  pin_spin (200);
  focus = gtk_window_get_focus (GTK_WINDOW (f.window));
  g_assert_nonnull (focus);
  g_assert_true (gtk_widget_compute_bounds (focus, GTK_WIDGET (f.wrapper), &bounds));
  g_assert_cmpfloat (bounds.origin.y, >=, H - 1);
  pin_fixture_finish (&f);
}

static void
test_h11_height (void)
{
  PinFixture   f;
  GtkSettings *settings = gtk_settings_get_default ();
  int          dpi;
  int          h;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 202);
  expect (&f, TRUE, 2, 7, 0);
  g_object_get (settings, "gtk-xft-dpi", &dpi, NULL);
  g_object_set (settings, "gtk-xft-dpi", dpi * 3 / 2, NULL);
  pin_spin (200);
  g_assert_true (priel_pinned_header_get_pinned (f.wrapper, NULL, NULL, NULL, &h) || h == 0);
  if (h)
    g_assert_cmpint (h, >, H);
  g_object_set (settings, "gtk-xft-dpi", dpi, NULL);
  pin_spin (200);
  g_assert_true (priel_pinned_header_get_pinned (f.wrapper, NULL, NULL, NULL, &h));
  g_assert_cmpint (h, ==, H);
  pin_fixture_finish (&f);
}

static void
test_h12_model (void)
{
  PinFixture f;
  guint      s, e;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 202);
  expect (&f, TRUE, 2, 7, 0);
  g_list_store_remove (f.store, 1);
  pin_spin (200);
  if (priel_pinned_header_get_pinned (f.wrapper, &s, &e, NULL, NULL)) {
    g_assert_cmpuint (s, <, e);
    g_assert_cmpuint (e, <=, g_list_model_get_n_items (G_LIST_MODEL (f.model)));
  }
  pin_fixture_finish (&f);
}

static void
test_long_section (void)
{
  static const guint sizes[] = { 3, 400, 2, 1, 5 };
  PinFixture         f;

  pin_fixture_init (&f, sizes, G_N_ELEMENTS (sizes), "rich-list");
  pin_scroll_to (&f, 4000);
  expect (&f, TRUE, 3, 403, 0);
  pin_scroll_to (&f, 12000);
  expect (&f, TRUE, 3, 403, 0);
  pin_scroll_to (&f, 0);
  expect (&f, FALSE, 0, 0, 0);
  pin_fixture_finish (&f);
}

static void
test_one_row_section (void)
{
  static const guint sizes[] = { 3, 1, 1, 4 };
  PinFixture         f;
  guint              s, e;

  pin_fixture_init (&f, sizes, G_N_ELEMENTS (sizes), "rich-list");
  for (int v = 1; v < 400; v += 7) {
    pin_scroll_to (&f, v);
    if (priel_pinned_header_get_pinned (f.wrapper, &s, &e, NULL, NULL))
      g_assert_cmpuint (e, >, s);
  }
  pin_fixture_finish (&f);
}

static void
on_factory_bind (GtkSignalListItemFactory *fa G_GNUC_UNUSED, GtkListHeader *header, gpointer d G_GNUC_UNUSED)
{
  gtk_label_set_label (GTK_LABEL (gtk_list_header_get_child (header)), "other");
}

static void
test_factory_change_under_screen (void)
{
  PinFixture          f;
  GtkListItemFactory *other = gtk_signal_list_item_factory_new ();

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 202);
  expect (&f, TRUE, 2, 7, 0);
  g_signal_connect (other, "setup", G_CALLBACK (pin_header_setup), NULL);
  g_signal_connect (other, "bind", G_CALLBACK (on_factory_bind), NULL);
  gtk_list_view_set_header_factory (f.list, other);
  pin_spin (200);
  expect (&f, TRUE, 2, 7, 0);
  pin_scroll_to (&f, 300);
  expect (&f, TRUE, 2, 7, 0);
  g_object_unref (other);
  pin_fixture_finish (&f);
}

/* From the start the list goes to the focus, and to a row the app asks for. */
static void
test_leaves_the_start (gconstpointer data)
{
  PinFixture      f;
  GtkWidget      *row = NULL;
  graphene_rect_t bounds;
  gboolean        focus = GPOINTER_TO_INT (data);

  pin_fixture_init (&f, NULL, 0, "rich-list");
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);
  gtk_widget_queue_allocate (GTK_WIDGET (f.wrapper));
  gtk_list_view_scroll_to (f.list, 8, focus ? GTK_LIST_SCROLL_FOCUS : GTK_LIST_SCROLL_NONE, NULL);
  pin_spin (200);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), >, H);
  if (focus) {
    row = gtk_window_get_focus (GTK_WINDOW (f.window));
    g_assert_nonnull (row);
    g_assert_true (gtk_widget_compute_bounds (row, f.scrolled, &bounds));
    g_assert_cmpfloat (bounds.origin.y, >=, H - 1);
    g_assert_cmpfloat (bounds.origin.y + bounds.size.height, <=, 294 + 1);
  }
  pin_fixture_finish (&f);
}

/* From the start to the far end of a long list, as the End key goes (#24). */
static void
test_start_to_end (gconstpointer data)
{
  static const guint tens[] = { 50, 50, 50, 50, 50, 50, 50, 50, 50, 50 };
  PinFixture         f;
  gboolean           key = GPOINTER_TO_INT (data);

  pin_fixture_init (&f, tens, G_N_ELEMENTS (tens), "rich-list");
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);
  if (key)
    g_assert_true (gtk_widget_activate_action (GTK_WIDGET (f.list), "list.scroll-to-item", "u", 499));
  else
    gtk_list_view_scroll_to (f.list, 499, GTK_LIST_SCROLL_FOCUS, NULL);
  pin_spin (300);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), >=,
                     gtk_adjustment_get_upper (f.adj) - gtk_adjustment_get_page_size (f.adj) - 1);
  pin_fixture_finish (&f);
}

/* What the list view does for KEY, without the window having the keyboard. */
static void
press (GtkListView *list, guint key)
{
  g_autoptr (GListModel) controllers = gtk_widget_observe_controllers (GTK_WIDGET (list));

  for (guint i = 0; i < g_list_model_get_n_items (controllers); i++) {
    g_autoptr (GListModel) shortcuts = g_list_model_get_item (controllers, i);

    if (!GTK_IS_SHORTCUT_CONTROLLER (shortcuts))
      continue;
    for (guint j = 0; j < g_list_model_get_n_items (shortcuts); j++) {
      g_autoptr (GtkShortcut) shortcut = g_list_model_get_item (shortcuts, j);
      GtkShortcutTrigger *trigger = gtk_shortcut_get_trigger (shortcut);

      if (GTK_IS_KEYVAL_TRIGGER (trigger) && gtk_keyval_trigger_get_keyval (GTK_KEYVAL_TRIGGER (trigger)) == key &&
          gtk_keyval_trigger_get_modifiers (GTK_KEYVAL_TRIGGER (trigger)) == 0) {
        g_assert_true (gtk_shortcut_action_activate (gtk_shortcut_get_action (shortcut), 0, GTK_WIDGET (list),
                                                     gtk_shortcut_get_arguments (shortcut)));
        return;
      }
    }
  }
  g_assert_not_reached ();
}

/* The Home key goes to the start: past the space a sidebar's list has around its content, and past the
 * upper part of a first header that is taller than its copy (#24). */
static void
test_home (gconstpointer data)
{
  static const guint tens[] = { 50, 50, 50, 50, 50 };
  PinFixture         f;
  gboolean           tall = GPOINTER_TO_INT (data);
  GtkWidget         *row;
  graphene_rect_t    bounds;

  pin_fixture_init (&f, tens, G_N_ELEMENTS (tens), tall ? "rich-list" : "navigation-sidebar");
  if (tall) {
    GtkWidget *header = gtk_widget_get_first_child (GTK_WIDGET (f.list));

    gtk_widget_set_size_request (gtk_widget_get_first_child (header), -1, 100);
    pin_spin (100);
  }
  press (f.list, GDK_KEY_End);
  pin_spin (200);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), >, 2000);
  g_assert_true (priel_pinned_header_get_pinned (f.wrapper, NULL, NULL, NULL, NULL));

  press (f.list, GDK_KEY_Home);
  pin_spin (200);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);
  g_assert_false (priel_pinned_header_get_pinned (f.wrapper, NULL, NULL, NULL, NULL));
  row = gtk_window_get_focus (GTK_WINDOW (f.window));
  g_assert_nonnull (row);
  g_assert_true (gtk_widget_compute_bounds (row, f.scrolled, &bounds));
  g_assert_cmpfloat (bounds.origin.y, >=, 0);
  g_assert_cmpfloat (bounds.origin.y + bounds.size.height, <=, 294);
  pin_fixture_finish (&f);
}

/* Where the start would push the first row out of the view, the row wins: it is only moved out from under
 * the header. */
static void
test_home_shows_the_row (void)
{
  static const guint tens[] = { 50, 50, 50, 50, 50 };
  PinFixture         f;
  GtkWidget         *row;
  graphene_rect_t    bounds;

  pin_fixture_init (&f, tens, G_N_ELEMENTS (tens), "rich-list");
  gtk_widget_set_size_request (gtk_widget_get_first_child (gtk_widget_get_first_child (GTK_WIDGET (f.list))), -1, 280);
  pin_spin (100);
  press (f.list, GDK_KEY_End);
  pin_spin (200);
  press (f.list, GDK_KEY_Home);
  pin_spin (200);
  row = gtk_window_get_focus (GTK_WINDOW (f.window));
  g_assert_nonnull (row);
  g_assert_true (gtk_widget_compute_bounds (row, f.scrolled, &bounds));
  g_assert_cmpfloat (bounds.origin.y, >=, H);
  g_assert_cmpfloat (bounds.origin.y + bounds.size.height, <=, 294);
  pin_fixture_finish (&f);
}

/* A row that is cut off at the lower edge comes in whole, however short the way: here 30 px, less than
 * the first header. */
static void
test_short_scroll_to (void)
{
  PinFixture f;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  gtk_list_view_scroll_to (f.list, 4, GTK_LIST_SCROLL_NONE, NULL);
  pin_spin (200);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 2 * H + 5 * 48 - 294);
  pin_fixture_finish (&f);
}

/* The list anchors on its first row when it is allocated for the first time, and the start stays the
 * start: with the focus somewhere else, too, when nothing else brings the header back. */
static void
test_opens_at_the_start (void)
{
  PinFixture f;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);
  g_object_ref (f.model);
  gtk_list_view_set_model (f.list, NULL);
  gtk_window_set_focus (GTK_WINDOW (f.window), NULL);
  pin_spin (60);
  gtk_list_view_set_model (f.list, f.model);
  g_object_unref (f.model);
  pin_spin (200);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);
  expect (&f, FALSE, 0, 0, 0);
  pin_fixture_finish (&f);
}

/* A first header that is taller than its copy is pinned when what the copy shows, its lower end,
 * reaches the top. */
static void
test_tall_first_header (void)
{
  PinFixture f;
  GtkWidget *header;
  int        tall = 100, padding;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  header = gtk_widget_get_first_child (GTK_WIDGET (f.list));
  g_assert_true (GTK_IS_LABEL (gtk_widget_get_first_child (header)));
  padding = H - gtk_widget_get_height (header);
  g_assert_cmpint (padding, >, 0);
  gtk_widget_set_size_request (gtk_widget_get_first_child (header), -1, tall);
  pin_spin (100);
  pin_scroll_to (&f, tall + padding - H);
  expect (&f, FALSE, 0, 0, 0);
  pin_scroll_to (&f, tall + padding - H + 1);
  expect (&f, TRUE, 0, 2, 0);
  pin_fixture_finish (&f);
}

static void
count_unmap (guint *count)
{
  (*count)++;
}

/* A click on a button in the pinned header survives a scroll by a pixel and a change of the model. */
static void
test_copy_stays_mapped (void)
{
  PinFixture f;
  GtkWidget *copy;
  guint      unmaps = 0;

  pin_fixture_init (&f, NULL, 0, "rich-list");
  pin_scroll_to (&f, 202);
  expect (&f, TRUE, 2, 7, 0);
  for (copy = gtk_widget_get_first_child (GTK_WIDGET (f.wrapper)); copy; copy = gtk_widget_get_next_sibling (copy))
    if (gtk_widget_has_css_class (copy, "pinned"))
      break;
  g_assert_nonnull (copy);
  g_assert_true (gtk_widget_get_mapped (copy));
  g_signal_connect_swapped (copy, "unmap", G_CALLBACK (count_unmap), &unmaps);
  pin_scroll_to (&f, 203);
  pin_scroll_to (&f, 210);
  g_list_store_remove (f.store, 4);
  pin_spin (60);
  expect (&f, TRUE, 2, 7, 0);
  g_assert_cmpuint (unmaps, ==, 0);
  pin_scroll_to (&f, 0);
  g_assert_cmpuint (unmaps, ==, 1);
  pin_fixture_finish (&f);
}

/* Rows of 34 to 124 px that the list view cannot know before it has shown them. */
static void
uneven_bind (GtkSignalListItemFactory *f G_GNUC_UNUSED, GtkListItem *item, gpointer d G_GNUC_UNUSED)
{
  gtk_widget_set_size_request (gtk_list_item_get_child (item), -1, 34 + gtk_list_item_get_position (item) * 7 % 4 * 30);
}

/* Where the header with LABEL is, or G_MAXINT if it is not shown. */
static int
header_top (PinFixture *f, const char *label)
{
  for (GtkWidget *t = gtk_widget_get_first_child (GTK_WIDGET (f->list)); t; t = gtk_widget_get_next_sibling (t)) {
    GtkWidget      *header = gtk_widget_get_first_child (t);
    graphene_rect_t b;

    if (GTK_IS_LABEL (header) && g_str_equal (gtk_label_get_label (GTK_LABEL (header)), label) &&
        gtk_widget_get_child_visible (t) && gtk_widget_compute_bounds (t, GTK_WIDGET (f->wrapper), &b))
      return (int) lroundf (b.origin.y);
  }
  return G_MAXINT;
}

/* To any section from anywhere, by its first row, its last or one between: its header is at the top in
 * the next frame and stays there, unless the list ends before. */
static void
test_scroll_to_section (gconstpointer data)
{
  static const guint sizes[] = { 3, 1, 12, 2, 1, 1, 30, 5, 2, 9, 1, 4, 17, 2, 6, 8 };
  static const guint order[] = { 6, 2, 12, 0, 9, 10, 5, 4, 15, 1, 13, 12, 3, 14, 0, 7, 6, 8, 11 };
  PinFixture         f;
  guint              wrong = 0;

  pin_use_scroll_view = GPOINTER_TO_INT (data);
  pin_fixture_init (&f, sizes, G_N_ELEMENTS (sizes), "rich-list");
  g_signal_connect (gtk_list_view_get_factory (f.list), "bind", G_CALLBACK (uneven_bind), NULL);

  for (guint i = 0; i < 3 * G_N_ELEMENTS (order); i++) {
    guint            section = order[i % G_N_ELEMENTS (order)], start = 0, in = 0;
    g_autofree char *label = g_strdup_printf ("Section %c", 'A' + section);
    double           end;
    int              soon, later;

    for (guint k = 0; k < section; k++)
      start += sizes[k];
    in = i % 3 == 0 ? 0 : i % 3 == 1 ? sizes[section] - 1
                                     : sizes[section] / 2;
    priel_pinned_header_scroll_to_section (f.wrapper, start + in);
    pin_spin (40);
    soon = header_top (&f, label);
    pin_spin (120);
    later = header_top (&f, label);
    end = gtk_adjustment_get_upper (f.adj) - gtk_adjustment_get_page_size (f.adj);
    if ((soon != 0 || later != 0) && !(soon == later && later > 0 && later < 294 && gtk_adjustment_get_value (f.adj) >= end - 1)) {
      g_test_message ("%s by row %u: at %d, then %d, value %f of %f", label, in, soon, later, gtk_adjustment_get_value (f.adj), end);
      wrong++;
    }
  }
  g_assert_cmpuint (wrong, ==, 0);

  /* Behind the end there is nothing to go to. */
  priel_pinned_header_scroll_to_section (f.wrapper, 0);
  pin_spin (40);
  priel_pinned_header_scroll_to_section (f.wrapper, g_list_model_get_n_items (G_LIST_MODEL (f.model)));
  pin_spin (40);
  g_assert_cmpint (header_top (&f, "Section A"), ==, 0);
  pin_fixture_finish (&f);
  pin_use_scroll_view = FALSE;
}

/* Rows that come and go above and in the section that is pinned, one by one or all in one frame. The
 * row with the focus stays, or the list goes where the focus goes. */
static void
test_changes_above (gconstpointer data)
{
  static const struct
  {
    guint section, at;
    int   change;
  } steps[] = { { 0, 0, 1 }, { 1, 5, 1 }, { 0, 3, 1 }, { 2, 0, 1 }, { 1, 0, 1 }, { 3, 0, 1 }, { 3, 7, 1 }, { 0, 2, -1 }, { 2, 1, 1 }, { 0, 0, 1 }, { 4, 0, 1 }, { 1, 2, -1 } };
  PinFixture  f;
  guint       sizes[] = { 2, 5, 3, 6, 4 };
  const char *added[] = { NULL, NULL };

  pin_fixture_init (&f, NULL, 0, "rich-list");
  priel_pinned_header_scroll_to_section (f.wrapper, 10);
  pin_spin (60);
  pin_scroll_to (&f, gtk_adjustment_get_value (f.adj) + 20);
  expect (&f, TRUE, 10, 16, 0);

  for (guint i = 0; i < G_N_ELEMENTS (steps); i++) {
    g_autoptr (GtkStringList) rows = g_list_model_get_item (G_LIST_MODEL (f.store), steps[i].section);
    g_autofree char *text = g_strdup_printf ("s%u new%u", steps[i].section, i);
    guint            start = 0, s = 0, e = 0;

    added[0] = text;
    gtk_string_list_splice (rows, steps[i].at, steps[i].change < 0, steps[i].change > 0 ? added : NULL);
    sizes[steps[i].section] += steps[i].change;
    if (GPOINTER_TO_INT (data) && i + 1 < G_N_ELEMENTS (steps))
      continue;
    pin_spin (60);
    for (guint k = 0; k < 3; k++)
      start += sizes[k];
    g_assert_true (priel_pinned_header_get_pinned (f.wrapper, &s, &e, NULL, NULL));
    g_test_message ("step %u: %u to %u, should be %u to %u", i, s, e, start, start + sizes[3]);
    g_assert_cmpuint (s, ==, start);
    g_assert_cmpuint (e, ==, start + sizes[3]);
  }

  /* And a jump finds its header after that. */
  for (guint k = 0, start = 0; k < 5; start += sizes[k++]) {
    g_autofree char *label = g_strdup_printf ("Section %c", 'A' + k);

    priel_pinned_header_scroll_to_section (f.wrapper, start);
    pin_spin (60);
    if (k < 4)
      g_assert_cmpint (header_top (&f, label), ==, 0);
  }
  pin_fixture_finish (&f);
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/pinned-header-motion/h1-rest", test_h1_rest);
  g_test_add_func ("/pinned-header-motion/h2-h3-h4-section", test_h2_h3_h4);
  g_test_add_func ("/pinned-header-motion/h5-h6-handover", test_h5_h6_handover);
  g_test_add_func ("/pinned-header-motion/h7-jumps", test_h7_jumps);
  g_test_add_func ("/pinned-header-motion/h8-refresh-gap", test_h8_refresh_gap);
  g_test_add_func ("/pinned-header-motion/h9-displaced", test_h9_displaced);
  g_test_add_func ("/pinned-header-motion/h13-tail-holds-the-strip", test_h13_tail_holds_the_strip);
  g_test_add_func ("/pinned-header-motion/h10-focus", test_h10_focus);
  g_test_add_func ("/pinned-header-motion/h11-height", test_h11_height);
  g_test_add_func ("/pinned-header-motion/h12-model", test_h12_model);
  g_test_add_func ("/pinned-header-motion/long-section", test_long_section);
  g_test_add_func ("/pinned-header-motion/one-row-section", test_one_row_section);
  g_test_add_func ("/pinned-header-motion/factory-change", test_factory_change_under_screen);
  g_test_add_data_func ("/pinned-header-motion/leaves-the-start/focus", GINT_TO_POINTER (1), test_leaves_the_start);
  g_test_add_data_func ("/pinned-header-motion/leaves-the-start/app", GINT_TO_POINTER (0), test_leaves_the_start);
  g_test_add_func ("/pinned-header-motion/opens-at-the-start", test_opens_at_the_start);
  g_test_add_data_func ("/pinned-header-motion/start-to-end/scroll-to", GINT_TO_POINTER (0), test_start_to_end);
  g_test_add_data_func ("/pinned-header-motion/start-to-end/action", GINT_TO_POINTER (1), test_start_to_end);
  g_test_add_data_func ("/pinned-header-motion/home/padding", GINT_TO_POINTER (0), test_home);
  g_test_add_data_func ("/pinned-header-motion/home/tall-header", GINT_TO_POINTER (1), test_home);
  g_test_add_func ("/pinned-header-motion/home/shows-the-row", test_home_shows_the_row);
  g_test_add_func ("/pinned-header-motion/short-scroll-to", test_short_scroll_to);
  g_test_add_data_func ("/pinned-header-motion/scroll-to-section/scrolled-window", GINT_TO_POINTER (0), test_scroll_to_section);
  g_test_add_data_func ("/pinned-header-motion/scroll-to-section/scroll-view", GINT_TO_POINTER (1), test_scroll_to_section);
  g_test_add_data_func ("/pinned-header-motion/changes-above/one-by-one", GINT_TO_POINTER (0), test_changes_above);
  g_test_add_data_func ("/pinned-header-motion/changes-above/at-once", GINT_TO_POINTER (1), test_changes_above);
  g_test_add_func ("/pinned-header-motion/tall-first-header", test_tall_first_header);
  g_test_add_func ("/pinned-header-motion/copy-stays-mapped", test_copy_stays_mapped);
  return g_test_run ();
}
