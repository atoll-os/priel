/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* A finger on the content of a sheet that scrolls (docs/design/adaptive-pane.md, "A swipe on the
 * content"): it scrolls, and at the top a swipe down closes the sheet. */

#include <adwaita.h>
#include <glib/gstdio.h>
#include <priel.h>

#include "priel-test-inject.h"
#include "priel-test-log.h"

#define WIDTH 360
#define HEIGHT 720
#define ROWS 40

typedef enum {
  STOCK,
  SCROLL_VIEW,
  REFRESH_VIEW,
} Kind;

typedef struct
{
  GtkWidget         *window;
  PrielAdaptivePane *pane;
  GtkWidget         *scroller;
  GtkAdjustment     *adj;
  guint              activated;
  guint              refreshes;
} Fixture;

static void
activated_cb (Fixture *f)
{
  f->activated++;
}

static void
refresh_cb (Fixture *f)
{
  f->refreshes++;
}

static void
fixture_init (Fixture *f, Kind kind)
{
  GtkWidget *list = gtk_list_box_new ();
  GtkWidget *content;

  memset (f, 0, sizeof *f);
  for (guint i = 0; i < ROWS; i++) {
    g_autofree char *text = g_strdup_printf ("Row %u", i);

    gtk_list_box_append (GTK_LIST_BOX (list), g_object_new (ADW_TYPE_ACTION_ROW, "title", text, "activatable", TRUE, NULL));
  }
  g_signal_connect_swapped (list, "row-activated", G_CALLBACK (activated_cb), f);

  if (kind == SCROLL_VIEW) {
    f->scroller = priel_scroll_view_new ();
    priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (f->scroller), list);
    f->adj = priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (f->scroller));
  } else {
    f->scroller = gtk_scrolled_window_new ();
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (f->scroller), list);
    f->adj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (f->scroller));
  }
  content = f->scroller;
  gtk_widget_set_size_request (content, -1, 560);
  if (kind == REFRESH_VIEW) {
    content = priel_refresh_view_new ();
    priel_refresh_view_set_child (PRIEL_REFRESH_VIEW (content), f->scroller);
    g_signal_connect_swapped (content, "refresh-requested", G_CALLBACK (refresh_cb), f);
  }

  f->pane = PRIEL_ADAPTIVE_PANE (priel_adaptive_pane_new ());
  priel_adaptive_pane_set_title (f->pane, "Rows");
  priel_adaptive_pane_set_child (f->pane, gtk_label_new ("Behind"));
  priel_adaptive_pane_set_content (f->pane, content);
  f->window = adw_window_new ();
  adw_window_set_content (ADW_WINDOW (f->window), GTK_WIDGET (f->pane));
  gtk_window_set_default_size (GTK_WINDOW (f->window), WIDTH, HEIGHT);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  priel_test_inject_spin (400);
  priel_adaptive_pane_set_open (f->pane, TRUE);
  priel_test_inject_spin (700);
  g_assert_cmpfloat (gtk_adjustment_get_upper (f->adj), >, gtk_adjustment_get_page_size (f->adj) + 400);
}

static void
fixture_done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
  priel_test_inject_spin (50);
}

/* One finger from the middle of the list, DX and then DY far, in 200 ms. It rests before it lifts, so
 * that nothing flies on. BACK takes it on from there, in the same touch. */
static void
swipe (Fixture *f, double dx, double dy, double back)
{
  g_autofree char *path = g_build_filename (g_get_tmp_dir (), "priel-sheet-swipe-XXXXXX", NULL);
  g_autoptr (GString) trace = g_string_new (NULL);
  graphene_rect_t bounds;
  double          x, y;
  int             t = 0, fd = g_mkstemp (path);

  g_assert_cmpint (fd, >=, 0);
  g_assert_true (gtk_widget_compute_bounds (f->scroller, f->window, &bounds));
  x = bounds.origin.x + bounds.size.width / 2;
  y = bounds.origin.y + (dy < 0 ? 450 : 100);
  for (int i = 0; i <= 25; i++, t += 8)
    g_string_append_printf (trace, "%d %.1f %.1f\n", t, x + dx * i / 25, y + dy * i / 25);
  for (int i = 1; back != 0 && i <= 25; i++, t += 8)
    g_string_append_printf (trace, "%d %.1f %.1f\n", t, x + dx, y + dy + back * i / 25);
  for (int i = 0; i < 12; i++, t += 8)
    g_string_append_printf (trace, "%d %.1f %.1f\n", t, x + dx, y + dy + back);
  g_assert_true (g_file_set_contents (path, trace->str, -1, NULL));
  close (fd);
  priel_test_inject_trace (path, 400);
  g_unlink (path);
  g_test_message ("%+.0f,%+.0f%+.0f: %s, value %.1f", dx, dy, back, priel_adaptive_pane_get_open (f->pane) ? "open" : "closed",
                  gtk_adjustment_get_value (f->adj));
}

static void
test_closes_at_top (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));

  /* Away from the top it scrolls, there and back, and the sheet stays. */
  swipe (&f, 0, -300, 0);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), >, 200);
  swipe (&f, 0, 120, 0);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), >, 50);

  /* A touch that arrives at the top while it scrolls goes no further. */
  swipe (&f, 0, 420, 0);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);

  /* Sideways, and up and down again in one touch: not a swipe down. */
  swipe (&f, 120, 10, 0);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  swipe (&f, 0, -60, 300);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);

  /* Down and back up: the sheet follows the finger, stays, and nothing has scrolled. The list scrolls
   * again after that. */
  swipe (&f, 0, 200, -200);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);
  swipe (&f, 0, -200, 0);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), >, 100);
  swipe (&f, 0, 420, 0);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);

  swipe (&f, 0, 420, 0);
  g_assert_false (priel_adaptive_pane_get_open (f.pane));
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, 0);
  g_assert_cmpuint (f.activated, ==, 0);

  /* And everything again in the next sheet. */
  priel_adaptive_pane_set_open (f.pane, TRUE);
  priel_test_inject_spin (700);
  if (GTK_IS_SCROLLED_WINDOW (f.scroller))
    g_assert_true (gtk_scrolled_window_get_kinetic_scrolling (GTK_SCROLLED_WINDOW (f.scroller)));
  swipe (&f, 0, -200, 0);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), >, 100);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  fixture_done (&f);
}

/* A list that can be pulled down to refresh keeps the swipe. */
static void
test_refresh_keeps_it (void)
{
  Fixture f;

  fixture_init (&f, REFRESH_VIEW);
  swipe (&f, 0, 420, 0);
  g_assert_true (priel_adaptive_pane_get_open (f.pane));
  g_assert_cmpuint (f.refreshes, ==, 1);
  fixture_done (&f);
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_data_func ("/sheet-swipe/closes-at-top/scrolled-window", GINT_TO_POINTER (STOCK), test_closes_at_top);
  g_test_add_data_func ("/sheet-swipe/closes-at-top/scroll-view", GINT_TO_POINTER (SCROLL_VIEW), test_closes_at_top);
  g_test_add_func ("/sheet-swipe/refresh-keeps-it", test_refresh_keeps_it);
  return g_test_run ();
}
