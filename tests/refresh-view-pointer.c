/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The refresh view's pointer path (P63, docs/design/touch-arbitration.md point 6 and the table
 * "Pointer, wheel and touchpad"), on pointer input injected through the private compositor
 * (bench/inject): V62, V67, and the wheel and two-finger rows. */

#include <adwaita.h>
#include <priel.h>

#include "priel-refresh-view-private.h"
#include "priel-test-log.h"

typedef struct
{
  GtkWidget     *window;
  GtkWidget     *view;
  GtkAdjustment *vadj;
  guint          requests;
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

static void
fixture_init (Fixture *f,
              gboolean allow_mouse_drag,
              double   scrolled)
{
  GtkWidget *list = gtk_list_box_new ();
  GtkWidget *sw = gtk_scrolled_window_new ();

  memset (f, 0, sizeof *f);
  g_object_set (gtk_settings_get_default (), "gtk-dnd-drag-threshold", 16, NULL);
  for (int i = 0; i < 100; i++)
    gtk_list_box_append (GTK_LIST_BOX (list), gtk_label_new ("Row"));
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (sw), list);
  gtk_widget_set_vexpand (sw, TRUE);
  f->vadj = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (sw));

  f->view = g_object_new (PRIEL_TYPE_REFRESH_VIEW, "child", sw, "allow-mouse-drag", allow_mouse_drag, NULL);
  g_signal_connect (f->view, "refresh-requested", G_CALLBACK (on_requested), f);

  f->window = gtk_window_new ();
  gtk_window_set_child (GTK_WINDOW (f->window), f->view);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (f->view) && gtk_widget_get_width (f->view) > 0); i++)
    spin (10);
  spin (500);
  if (scrolled > 0) {
    gtk_adjustment_set_value (f->vadj, scrolled);
    spin (300);
  }
}

static void
on_injected (GObject *source      G_GNUC_UNUSED,
             GAsyncResult *result G_GNUC_UNUSED,
             gpointer             done)
{
  *(gboolean *) done = TRUE;
}

static void
inject (const char *a,
        const char *b,
        const char *c,
        const char *d,
        const char *e,
        const char *f)
{
  const char  *argv[] = { "python3", INJECT_PROGRAM, a, b, c, d, e, f, NULL };
  GError      *error = NULL;
  GSubprocess *proc = g_subprocess_newv (argv, G_SUBPROCESS_FLAGS_NONE, &error);
  gboolean     done = FALSE;

  g_assert_no_error (error);
  g_subprocess_wait_async (proc, NULL, on_injected, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_true (g_subprocess_get_successful (proc));
  g_object_unref (proc);
  spin (1500);
}

static void
done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
}

static void
test_wheel_up_at_top_arms (void)
{
  Fixture f;

  fixture_init (&f, FALSE, 0);
  inject ("--scroll", "180", "300", "up", "3", NULL);
  g_assert_cmpuint (f.requests, ==, 1);
  g_assert_true (priel_refresh_view_get_refreshing (PRIEL_REFRESH_VIEW (f.view)));
  /* A pointer has no haptic. */
  g_assert_cmpuint (priel_refresh_view_get_haptic_count (PRIEL_REFRESH_VIEW (f.view), 0), ==, 0);
  g_assert_cmpuint (priel_refresh_view_get_haptic_count (PRIEL_REFRESH_VIEW (f.view), 1), ==, 0);
  done (&f);
}

/* The wheel down is the list's: no pull, no request (V62). */
static void
test_wheel_down_scrolls (void)
{
  Fixture f;

  fixture_init (&f, FALSE, 0);
  inject ("--scroll", "180", "300", "down", "3", NULL);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_cmpint (priel_refresh_view_get_gap (PRIEL_REFRESH_VIEW (f.view)), ==, 0);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), >, 0);
  done (&f);
}

/* Point 6: scrolling up to the top and stopping there began on a scrolled list. */
static void
test_scroll_to_top_does_not_refresh (void)
{
  Fixture f;

  fixture_init (&f, FALSE, 400);
  inject ("--scroll", "180", "300", "up", "8", NULL);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.vadj), ==, 0);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_false (priel_refresh_view_get_refreshing (PRIEL_REFRESH_VIEW (f.view)));
  done (&f);
}

static void
test_smooth_at_top_arms (void)
{
  Fixture f;

  fixture_init (&f, FALSE, 0);
  inject ("--smooth", "180", "300", "up", "10", NULL);
  g_assert_cmpuint (f.requests, ==, 1);
  done (&f);
}

/* Two events of 8 px are 40 px of pull, short of 144: it returns. */
static void
test_smooth_short_returns (void)
{
  Fixture f;

  fixture_init (&f, FALSE, 0);
  inject ("--smooth", "180", "300", "up", "2", NULL);
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_cmpint (priel_refresh_view_get_gap (PRIEL_REFRESH_VIEW (f.view)), ==, 0);
  g_assert_false (priel_refresh_view_get_pulling (PRIEL_REFRESH_VIEW (f.view)));
  done (&f);
}

static void
test_smooth_began_scrolled_never_arms (void)
{
  Fixture f;

  fixture_init (&f, FALSE, 120);
  inject ("--smooth", "180", "300", "up", "40", NULL);
  g_assert_cmpuint (f.requests, ==, 0);
  done (&f);
}

static void
test_primary_drag (gconstpointer data)
{
  gboolean allow = GPOINTER_TO_INT (data);
  Fixture  f;

  fixture_init (&f, allow, 0);
  inject ("--drag", "180", "100", "180", "300", NULL);
  g_assert_cmpuint (f.requests, ==, (guint) (allow ? 1 : 0));
  /* V67: no haptic for a mouse drag. */
  g_assert_cmpuint (priel_refresh_view_get_haptic_count (PRIEL_REFRESH_VIEW (f.view), 0), ==, 0);
  g_assert_cmpuint (priel_refresh_view_get_haptic_count (PRIEL_REFRESH_VIEW (f.view), 1), ==, 0);
  done (&f);
}

static void
test_middle_drag_does_nothing (void)
{
  Fixture f;

  fixture_init (&f, TRUE, 0);
  inject ("--drag", "180", "100", "180", "300", "274");
  g_assert_cmpuint (f.requests, ==, 0);
  g_assert_cmpint (priel_refresh_view_get_gap (PRIEL_REFRESH_VIEW (f.view)), ==, 0);
  done (&f);
}

static gboolean
refresh_during_pull (gpointer data)
{
  Fixture *f = data;

  if (!priel_refresh_view_get_pulling (PRIEL_REFRESH_VIEW (f->view)))
    return G_SOURCE_CONTINUE;
  priel_refresh_view_set_refreshing (PRIEL_REFRESH_VIEW (f->view), TRUE);
  return G_SOURCE_REMOVE;
}

/* The app starts a refresh while the wheel or two fingers pull: the next pull works again. */
static void
test_pulls_after_an_app_refresh (void)
{
  Fixture f;

  fixture_init (&f, FALSE, 0);
  g_timeout_add (2, refresh_during_pull, &f);
  inject ("--smooth", "180", "300", "up", "4", NULL);
  g_assert_true (priel_refresh_view_get_refreshing (PRIEL_REFRESH_VIEW (f.view)));
  g_assert_cmpuint (f.requests, ==, 0);
  priel_refresh_view_set_refreshing (PRIEL_REFRESH_VIEW (f.view), FALSE);
  spin (1000);
  inject ("--smooth", "180", "300", "up", "10", NULL);
  g_assert_cmpuint (f.requests, ==, 1);
  done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/refresh-view-pointer/wheel-up-at-top-arms", test_wheel_up_at_top_arms);
  g_test_add_func ("/refresh-view-pointer/wheel-down-scrolls", test_wheel_down_scrolls);
  g_test_add_func ("/refresh-view-pointer/scroll-to-top-does-not-refresh", test_scroll_to_top_does_not_refresh);
  g_test_add_func ("/refresh-view-pointer/smooth-at-top-arms", test_smooth_at_top_arms);
  g_test_add_func ("/refresh-view-pointer/smooth-short-returns", test_smooth_short_returns);
  g_test_add_func ("/refresh-view-pointer/smooth-began-scrolled-never-arms", test_smooth_began_scrolled_never_arms);
  g_test_add_data_func ("/refresh-view-pointer/primary-drag-off", GINT_TO_POINTER (FALSE), test_primary_drag);
  g_test_add_data_func ("/refresh-view-pointer/primary-drag-on", GINT_TO_POINTER (TRUE), test_primary_drag);
  g_test_add_func ("/refresh-view-pointer/middle-drag-does-nothing", test_middle_drag_does_nothing);
  g_test_add_func ("/refresh-view-pointer/pulls-after-an-app-refresh", test_pulls_after_an_app_refresh);
  return g_test_run ();
}
