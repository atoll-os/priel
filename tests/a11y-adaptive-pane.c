/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielAdaptivePane and assistive technology (docs/design/adaptive-pane.md, "Accessibility"): the
 * roles, the names, the relation inline and in the dialog, the announcement of the inline open,
 * the close button's name. */

#include <adwaita.h>
#include <priel.h>

#include "priel-adaptive-pane-private.h"
#include "priel-announce-private.h"
#include "priel-test-log.h"
#ifdef INJECT_PROGRAM
#include "priel-test-inject.h"
#endif

static struct
{
  guint                             count;
  char                             *message;
  GtkAccessibleAnnouncementPriority priority;
} announced;

static void
on_announce (GtkAccessible *accessible         G_GNUC_UNUSED,
             const char                       *message,
             GtkAccessibleAnnouncementPriority priority,
             gpointer data                     G_GNUC_UNUSED)
{
  announced.count++;
  g_free (announced.message);
  announced.message = g_strdup (message);
  announced.priority = priority;
}

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end) {
    g_main_context_iteration (NULL, FALSE);
    g_usleep (1000);
  }
}

static PrielAdaptivePane *
make_pane (GtkWidget                   **window,
           PrielAdaptivePanePresentation presentation)
{
  PrielAdaptivePane *pane = PRIEL_ADAPTIVE_PANE (priel_adaptive_pane_new ());

  *window = adw_window_new ();
  priel_adaptive_pane_set_child (pane, gtk_label_new ("Harbour"));
  priel_adaptive_pane_set_content (pane, gtk_label_new ("Mooring"));
  priel_adaptive_pane_set_title (pane, "Berth 12");
  priel_adaptive_pane_set_presentation (pane, presentation);
  adw_window_set_content (ADW_WINDOW (*window), GTK_WIDGET (pane));
  gtk_window_set_default_size (GTK_WINDOW (*window), 1100, 700);
  gtk_window_present (GTK_WINDOW (*window));
  spin (300);
  return pane;
}

static void
test_inline (void)
{
  GtkWidget         *window;
  PrielAdaptivePane *pane = make_pane (&window, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  GtkWidget         *toolbar = priel_adaptive_pane_get_toolbar (pane);
  GtkWidget         *button = priel_adaptive_pane_get_close_button (pane);
  g_autofree char   *error = NULL;

  announced.count = 0;
  priel_announce_set_hook (on_announce, NULL);
  priel_adaptive_pane_set_open (pane, TRUE);
  spin (300);

  g_assert_cmpint (gtk_accessible_get_accessible_role (GTK_ACCESSIBLE (toolbar)), ==, GTK_ACCESSIBLE_ROLE_GROUP);
  g_assert_true (gtk_test_accessible_has_relation (GTK_ACCESSIBLE (toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY));

  /* Opening inline moves no focus, so the title is announced, politely. */
  g_assert_cmpuint (announced.count, ==, 1);
  g_assert_cmpstr (announced.message, ==, "Berth 12");
  g_assert_cmpint (announced.priority, ==, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);

  error = gtk_test_accessible_check_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, "Close");
  g_assert_null (error);
  g_assert_cmpstr (gtk_widget_get_tooltip_text (button), ==, "Close");

  /* Replacing the title while open announces nothing more. */
  priel_adaptive_pane_set_title (pane, "Berth 13");
  spin (100);
  g_assert_cmpuint (announced.count, ==, 1);

  priel_announce_set_hook (NULL, NULL);
  gtk_window_destroy (GTK_WINDOW (window));
  spin (100);
}

static void
check_dialog (PrielAdaptivePanePresentation presentation)
{
  GtkWidget         *window;
  PrielAdaptivePane *pane = make_pane (&window, presentation);
  GtkWidget         *toolbar = priel_adaptive_pane_get_toolbar (pane);
  AdwDialog         *dialog;
  g_autofree char   *error = NULL;

  announced.count = 0;
  priel_announce_set_hook (on_announce, NULL);
  priel_adaptive_pane_set_open (pane, TRUE);
  spin (800);
  dialog = priel_adaptive_pane_get_dialog (pane);
  g_assert_nonnull (dialog);

  g_assert_cmpint (gtk_accessible_get_accessible_role (GTK_ACCESSIBLE (dialog)), ==, GTK_ACCESSIBLE_ROLE_DIALOG);
  g_assert_cmpstr (adw_dialog_get_title (dialog), ==, "Berth 12");
  g_assert_cmpint (gtk_accessible_get_accessible_role (GTK_ACCESSIBLE (toolbar)), ==, GTK_ACCESSIBLE_ROLE_GROUP);

  /* The name is the dialog's: the toolbar view's relation is reset so it is not read twice. */
  g_assert_false (gtk_test_accessible_has_relation (GTK_ACCESSIBLE (toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY));

  /* The focus move announces it; the pane adds nothing. */
  g_assert_cmpuint (announced.count, ==, 0);

  error = gtk_test_accessible_check_property (GTK_ACCESSIBLE (priel_adaptive_pane_get_close_button (pane)),
                                              GTK_ACCESSIBLE_PROPERTY_LABEL, "Close");
  g_assert_null (error);

  /* Back inline: the relation is back. */
  priel_adaptive_pane_set_presentation (pane, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  spin (300);
  g_assert_true (gtk_test_accessible_has_relation (GTK_ACCESSIBLE (toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY));

  priel_announce_set_hook (NULL, NULL);
  gtk_window_destroy (GTK_WINDOW (window));
  spin (100);
}

static void
test_dialog (void)
{
  check_dialog (PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
}

static void
test_sheet (void)
{
  check_dialog (PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET);
}

/* The popover is a dialog with the title as its name, which nothing in it shows. */
static void
test_popover (void)
{
  GtkWidget         *window;
  PrielAdaptivePane *pane = make_pane (&window, PRIEL_ADAPTIVE_PANE_PRESENTATION_POPOVER);
  GtkAccessible     *popover;
  g_autofree char   *error = NULL;

  announced.count = 0;
  priel_announce_set_hook (on_announce, NULL);
  priel_adaptive_pane_set_open (pane, TRUE);
  spin (300);
  popover = GTK_ACCESSIBLE (priel_adaptive_pane_get_popover (pane));
  g_assert_cmpint (gtk_accessible_get_accessible_role (popover), ==, GTK_ACCESSIBLE_ROLE_DIALOG);
  error = gtk_test_accessible_check_property (popover, GTK_ACCESSIBLE_PROPERTY_LABEL, "Berth 12");
  g_assert_null (error);
  priel_adaptive_pane_set_title (pane, "Berth 13");
  error = gtk_test_accessible_check_property (popover, GTK_ACCESSIBLE_PROPERTY_LABEL, "Berth 13");
  g_assert_null (error);
  g_assert_cmpuint (announced.count, ==, 0);

  priel_announce_set_hook (NULL, NULL);
  gtk_window_destroy (GTK_WINDOW (window));
  spin (100);
}

int
main (int   argc,
      char *argv[])
{
  g_setenv ("GTK_A11Y", "test", TRUE);
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
#ifdef INJECT_PROGRAM
  priel_test_hold_keyboard ();
#endif
  g_test_add_func ("/a11y-adaptive-pane/inline", test_inline);
  g_test_add_func ("/a11y-adaptive-pane/dialog", test_dialog);
  g_test_add_func ("/a11y-adaptive-pane/sheet", test_sheet);
  g_test_add_func ("/a11y-adaptive-pane/popover", test_popover);
  return g_test_run ();
}
