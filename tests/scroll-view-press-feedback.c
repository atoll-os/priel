/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* A row does not light up when the touch turns into a scroll. The Contacts rows of the demo (a
 * GtkListView of activatable, selectable items holding a PrielContextBin around a PrielSwipeBin) in
 * a PrielScrollView, fed a vertical drag through the private compositor (bench/inject). Every frame
 * the test walks the tree and records which widget carries :active or :hover. A touch
 * that scrolls shows none of them; a touch that stays put still shows :active after the press delay. */

#include <adwaita.h>
#include <priel.h>

#include "priel-scroll-view-private.h"
#include "priel-test-inject.h"
#include "priel-test-log.h"

#define LIT (GTK_STATE_FLAG_ACTIVE | GTK_STATE_FLAG_PRELIGHT)

typedef struct
{
  GtkWidget         *window;
  GtkWidget         *list;
  PrielScrollView   *view;
  GString           *log;
  GtkSelectionModel *selection;
  guint              lit_frames;
  guint              frames;
  guint              tick;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
item_setup (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
            GtkListItem                      *item)
{
  GtkWidget *swipe = g_object_new (PRIEL_TYPE_SWIPE_BIN, NULL);
  GtkWidget *outer = priel_context_bin_new ();
  GtkWidget *label = gtk_label_new ("Row");

  gtk_widget_set_margin_top (label, 12);
  gtk_widget_set_margin_bottom (label, 12);
  priel_swipe_bin_set_child (PRIEL_SWIPE_BIN (swipe), label);
  priel_context_bin_set_child (PRIEL_CONTEXT_BIN (outer), swipe);
  gtk_list_item_set_child (item, outer);
  gtk_list_item_set_activatable (item, TRUE);
  gtk_list_item_set_selectable (item, TRUE);
}

static double
y_in_view (GtkWidget *widget,
           Fixture   *f)
{
  graphene_point_t out = GRAPHENE_POINT_INIT (0, 0);

  if (!gtk_widget_compute_point (widget, GTK_WIDGET (f->view), &GRAPHENE_POINT_INIT (0, 0), &out))
    return -1;
  return out.y;
}

static void
walk (GtkWidget *widget,
      Fixture   *f,
      gboolean  *lit)
{
  GtkStateFlags flags = gtk_widget_get_state_flags (widget) & LIT;

  if (flags) {
    *lit = TRUE;
    g_string_append_printf (f->log, "frame %u v=%.0f: %s@y%.0f.%s%s%s\n", f->frames,
                            gtk_adjustment_get_value (priel_scroll_view_get_vadjustment (f->view)),
                            G_OBJECT_TYPE_NAME (widget),
                            y_in_view (widget, f),
                            flags & GTK_STATE_FLAG_ACTIVE ? " active" : "",
                            flags & GTK_STATE_FLAG_PRELIGHT ? " hover" : "",
                            flags & GTK_STATE_FLAG_SELECTED ? " selected" : "");
  }
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c))
    walk (c, f, lit);
}

static gboolean
on_tick (GtkWidget *widget    G_GNUC_UNUSED,
         GdkFrameClock *clock G_GNUC_UNUSED,
         gpointer             data)
{
  Fixture *f = data;
  gboolean lit = FALSE;

  f->frames++;
  for (GtkWidget *c = gtk_widget_get_first_child (GTK_WIDGET (f->list)); c; c = gtk_widget_get_next_sibling (c))
    walk (c, f, &lit);
  if (lit)
    f->lit_frames++;
  return G_SOURCE_CONTINUE;
}

static void
fixture_init (Fixture *f)
{
  GtkStringList      *strings = gtk_string_list_new (NULL);
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  GtkWidget          *list;

  memset (f, 0, sizeof *f);
  f->log = g_string_new (NULL);
  g_object_set (gtk_settings_get_default (), "gtk-dnd-drag-threshold", 16, NULL);
  for (int i = 0; i < 400; i++)
    gtk_string_list_append (strings, "Row");
  g_signal_connect (factory, "setup", G_CALLBACK (item_setup), NULL);
  f->selection = GTK_SELECTION_MODEL (gtk_multi_selection_new (G_LIST_MODEL (strings)));
  list = gtk_list_view_new (g_object_ref (f->selection), factory);
  gtk_list_view_set_single_click_activate (GTK_LIST_VIEW (list), TRUE);

  f->list = list;
  f->view = PRIEL_SCROLL_VIEW (priel_scroll_view_new ());
  priel_scroll_view_set_hscrollbar_policy (f->view, GTK_POLICY_NEVER);
  priel_scroll_view_set_vscrollbar_policy (f->view, GTK_POLICY_EXTERNAL);
  priel_scroll_view_set_child (f->view, list);
  gtk_widget_set_vexpand (GTK_WIDGET (f->view), TRUE);

  f->window = gtk_window_new ();
  gtk_window_set_child (GTK_WINDOW (f->window), GTK_WIDGET (f->view));
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (f->view)) && gtk_widget_get_width (GTK_WIDGET (f->view)) > 0); i++)
    spin (10);
  spin (300);
  f->tick = gtk_widget_add_tick_callback (f->window, on_tick, f, NULL);
}

static void
fixture_done (Fixture *f)
{
  gtk_widget_remove_tick_callback (f->window, f->tick);
  gtk_window_destroy (GTK_WINDOW (f->window));
  g_string_free (f->log, TRUE);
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
test_drag_lights_no_row (void)
{
  Fixture f;

  fixture_init (&f);
  inject ("vertical-scroll");
  g_assert_cmpfloat (gtk_adjustment_get_value (priel_scroll_view_get_vadjustment (f.view)), >, 250);
  g_assert_cmpuint (f.frames, >, 20);
  g_test_message ("selected: first row %d, count %u", gtk_selection_model_is_selected (f.selection, 0),
                  (guint) gtk_bitset_get_size (gtk_selection_model_get_selection (f.selection)));
  if (f.lit_frames)
    g_test_message ("%u of %u frames lit:\n%s", f.lit_frames, f.frames, f.log->str);
  g_assert_cmpuint (f.lit_frames, ==, 0);
  fixture_done (&f);
}

/* A finger that rests 112 ms and crosses the threshold at 128: with a press delay of 100 ms the row lit up
 * before the claim. The delay is 150 ms (P79), and a rest longer than that still shows a press, by design.
 * The trace stays well clear of both, because a busy machine hands the events over late. */
static void
test_rest_then_drag_lights_no_row (void)
{
  Fixture f;

  fixture_init (&f);
  inject ("vertical-scroll-rest");
  g_assert_cmpfloat (gtk_adjustment_get_value (priel_scroll_view_get_vadjustment (f.view)), >, 200);
  if (f.lit_frames)
    g_test_message ("%u of %u frames lit:\n%s", f.lit_frames, f.frames, f.log->str);
  g_assert_cmpuint (f.lit_frames, ==, 0);
  fixture_done (&f);
}

/* A fast swipe lands on the coast of the one before: the view claims at once, and the row under
 * the finger must not keep the :active that GTK's implicit grab gave it (Pascal, 6T, 2026-12-10). */
static void
test_catch_lights_no_row (void)
{
  Fixture f;

  fixture_init (&f);
  inject ("fling-wind-up");
  g_assert_cmpfloat (gtk_adjustment_get_value (priel_scroll_view_get_vadjustment (f.view)), >, 250);
  if (f.lit_frames)
    g_test_message ("%u of %u frames lit:\n%s", f.lit_frames, f.frames, f.log->str);
  g_assert_cmpuint (f.lit_frames, ==, 0);
  fixture_done (&f);
}

/* A long fling recycles the rows: the one the emulated pointer entered is unmapped, GTK picks the
 * row now under the stored point and hovers it, and it rides the scroll after the finger is gone. */
static void
test_fling_lights_no_hover (void)
{
  Fixture f;

  fixture_init (&f);
  inject ("fling");
  g_assert_cmpfloat (gtk_adjustment_get_value (priel_scroll_view_get_vadjustment (f.view)), >, 250);
  if (f.lit_frames)
    g_test_message ("%u of %u frames lit:\n%s", f.lit_frames, f.frames, f.log->str);
  g_assert_cmpuint (f.lit_frames, ==, 0);
  fixture_done (&f);
}

/* A tap ends with no leave from the emulated pointer: the row must not stay hovered after it. */
static void
test_tap_leaves_no_hover (void)
{
  Fixture          f;
  g_autofree char *path = g_build_filename (g_get_tmp_dir (), "priel-press-feedback-tap.trace", NULL);
  g_autofree char *trace = g_strdup_printf ("# surface 360x740\n0 180 600\n");
  gboolean         lit = FALSE;

  fixture_init (&f);
  g_assert_true (g_file_set_contents (path, trace, -1, NULL));
  priel_test_inject_trace (path, 1000);
  for (GtkWidget *c = gtk_widget_get_first_child (GTK_WIDGET (f.list)); c; c = gtk_widget_get_next_sibling (c))
    walk (c, &f, &lit);
  if (lit)
    g_test_message ("lit after the tap:\n%s", f.log->str);
  g_assert_false (lit);
  fixture_done (&f);
}

static guint
count_widgets (GtkWidget *widget)
{
  guint n = 1;

  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c))
    n += count_widgets (c);
  return n;
}

/* Taking the hover off a touch looks along the chain GTK hovered, not at every widget of the content: a
 * list that holds each row as a widget has thousands, and the walk cost ~12 ms in the frame that held the
 * touch on a OnePlus 6T (Pascal, 2026-12-10). A touch and its lift each clear once. */
static void
test_touch_clear_follows_the_hover_chain (void)
{
  Fixture          f;
  g_autofree char *path = g_build_filename (g_get_tmp_dir (), "priel-press-feedback-clear.trace", NULL);
  g_autofree char *trace = g_strdup_printf ("# surface 360x740\n0 180 600\n");
  guint            widgets;

  fixture_init (&f);
  widgets = count_widgets (GTK_WIDGET (f.list));
  g_assert_true (g_file_set_contents (path, trace, -1, NULL));
  priel_test_inject_trace (path, 1000);
  g_test_message ("content of %u widgets, %u visited by the clears", widgets, priel_scroll_view_get_hover_visits (f.view));
  g_assert_cmpuint (widgets, >, 100);
  g_assert_cmpuint (priel_scroll_view_get_hover_visits (f.view), >, 0);
  g_assert_cmpuint (priel_scroll_view_get_hover_visits (f.view), <, widgets / 4);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/press-feedback/drag-lights-no-row", test_drag_lights_no_row);
  g_test_add_func ("/press-feedback/rest-then-drag-lights-no-row", test_rest_then_drag_lights_no_row);
  g_test_add_func ("/press-feedback/catch-lights-no-row", test_catch_lights_no_row);
  g_test_add_func ("/press-feedback/fling-lights-no-hover", test_fling_lights_no_hover);
  g_test_add_func ("/press-feedback/tap-leaves-no-hover", test_tap_leaves_no_hover);
  g_test_add_func ("/press-feedback/touch-clear-follows-the-hover-chain", test_touch_clear_follows_the_hover_chain);
  return g_test_run ();
}
