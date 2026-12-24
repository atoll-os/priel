/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielAdaptivePane as a popover that becomes a sheet (docs/design/adaptive-pane.md, "The popover"). */

#include <adwaita.h>
#include <priel.h>

#include "priel-adaptive-pane-private.h"
#include "priel-test-log.h"
#ifdef INJECT_PROGRAM
#include "priel-test-inject.h"
#endif

typedef struct
{
  GtkWidget         *window;
  GtkWidget         *other;
  GtkWidget         *opener;
  PrielAdaptivePane *pane;
  GtkWidget         *entry;
  GtkWidget         *list;
  guint              closed;
  guint              entry_focused;
} Host;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
on_closed (Host *host)
{
  g_assert_false (priel_adaptive_pane_get_open (host->pane));
  host->closed++;
}

/* A button in a pane, as in a header bar. */
static void
host_init (Host *host, int width)
{
  GtkWidget     *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  GtkWidget     *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget     *scrolled = gtk_scrolled_window_new ();
  AdwBreakpoint *breakpoint = adw_breakpoint_new (adw_breakpoint_condition_parse ("min-width: 600sp"));
  GValue         value = G_VALUE_INIT;

  memset (host, 0, sizeof *host);
  host->window = adw_window_new ();
  host->pane = PRIEL_ADAPTIVE_PANE (priel_adaptive_pane_new ());
  host->opener = gtk_button_new_with_label ("Places");
  host->other = gtk_button_new_with_label ("Other");
  host->entry = gtk_entry_new ();
  host->list = gtk_list_box_new ();
  for (int i = 0; i < 40; i++)
    gtk_list_box_append (GTK_LIST_BOX (host->list), gtk_label_new ("Harbour"));
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), host->list);
  gtk_widget_set_size_request (scrolled, 250, 200);
  gtk_box_append (GTK_BOX (content), gtk_button_new_with_label ("Here"));
  gtk_box_append (GTK_BOX (content), host->entry);
  gtk_box_append (GTK_BOX (content), scrolled);

  priel_adaptive_pane_set_child (host->pane, host->opener);
  priel_adaptive_pane_set_content (host->pane, content);
  priel_adaptive_pane_set_title (host->pane, "Places");
  g_signal_connect_swapped (host->pane, "closed", G_CALLBACK (on_closed), host);
  gtk_widget_set_halign (GTK_WIDGET (host->pane), GTK_ALIGN_CENTER);

  g_value_init (&value, PRIEL_TYPE_ADAPTIVE_PANE_PRESENTATION);
  g_value_set_enum (&value, PRIEL_ADAPTIVE_PANE_PRESENTATION_POPOVER);
  adw_breakpoint_add_setter (breakpoint, G_OBJECT (host->pane), "presentation", &value);
  adw_window_add_breakpoint (ADW_WINDOW (host->window), breakpoint);

  gtk_box_append (GTK_BOX (box), host->other);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (host->pane));
  adw_window_set_content (ADW_WINDOW (host->window), box);
  gtk_window_set_default_size (GTK_WINDOW (host->window), width, 700);
  gtk_window_present (GTK_WINDOW (host->window));
  spin (500);
  gtk_widget_grab_focus (host->opener);
}

static void
host_done (Host *host)
{
  GtkWidget *window = host->window;

  g_object_add_weak_pointer (G_OBJECT (window), (gpointer *) &window);
  gtk_window_destroy (GTK_WINDOW (window));
  spin (200);
  g_assert_null (window);
}

static GtkWidget *
focus_of (Host *host)
{
  return gtk_window_get_focus (GTK_WINDOW (host->window));
}

static gboolean
has_focus (Host *host, GtkWidget *widget)
{
  GtkWidget *focus = focus_of (host);

  return focus && (focus == widget || gtk_widget_is_ancestor (focus, widget));
}

static gboolean
in_popover (Host *host)
{
  GtkWidget *popover = priel_adaptive_pane_get_popover (host->pane);

  return popover && gtk_widget_get_mapped (popover) &&
         gtk_widget_is_ancestor (priel_adaptive_pane_get_toolbar (host->pane), popover);
}

static gboolean
in_sheet (Host *host)
{
  AdwDialog *dialog = priel_adaptive_pane_get_dialog (host->pane);

  return dialog && gtk_widget_get_mapped (GTK_WIDGET (dialog)) &&
         gtk_widget_is_ancestor (priel_adaptive_pane_get_toolbar (host->pane), GTK_WIDGET (dialog));
}

/* As large as its content, without the header, and the focus inside. */
static void
test_open (void)
{
  Host       host;
  GtkWidget *toolbar;

  host_init (&host, 800);
  toolbar = priel_adaptive_pane_get_toolbar (host.pane);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  g_assert_true (in_popover (&host));
  g_assert_cmpint (gtk_widget_get_width (toolbar), ==, 250);
  g_assert_cmpint (gtk_widget_get_height (toolbar), ==, gtk_widget_get_height (priel_adaptive_pane_get_content (host.pane)));
  g_assert_false (gtk_widget_get_mapped (priel_adaptive_pane_get_close_button (host.pane)));
  g_assert_true (has_focus (&host, toolbar));

  priel_adaptive_pane_set_open (host.pane, FALSE);
  g_assert_true (has_focus (&host, host.opener));
  spin (100);
  g_assert_false (in_popover (&host));
  g_assert_cmpuint (host.closed, ==, 0);

  /* And again. */
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (200);
  g_assert_true (in_popover (&host));
  g_assert_true (has_focus (&host, toolbar));
  host_done (&host);
}

/* Open before the window is there. */
static void
test_open_early (void)
{
  Host host;

  host_init (&host, 800);
  gtk_widget_set_visible (host.window, FALSE);
  spin (100);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (100);
  g_assert_false (in_popover (&host));
  gtk_window_present (GTK_WINDOW (host.window));
  spin (400);
  g_assert_true (in_popover (&host));
  g_assert_cmpuint (host.closed, ==, 0);
  host_done (&host);
}

static void
check_state (Host *host)
{
  int from, to;

  g_assert_true (priel_adaptive_pane_get_open (host->pane));
  g_assert_cmpuint (host->closed, ==, 0);
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (host->entry)), ==, "Harbour");
  g_assert_true (gtk_editable_get_selection_bounds (GTK_EDITABLE (host->entry), &from, &to));
  g_assert_cmpint (from, ==, 1);
  g_assert_cmpint (to, ==, 4);
  g_assert_cmpfloat (gtk_adjustment_get_value (gtk_list_box_get_adjustment (GTK_LIST_BOX (host->list))), ==, 120);
  g_assert_true (has_focus (host, host->entry));
}

/* The window changes its width while the pane is open: the pane moves, and what is in it stays. */
static void
test_crossing (void)
{
  Host host;

  host_init (&host, 800);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  gtk_editable_set_text (GTK_EDITABLE (host.entry), "Harbour");
  gtk_widget_grab_focus (host.entry);
  gtk_editable_select_region (GTK_EDITABLE (host.entry), 1, 4);
  gtk_adjustment_set_value (gtk_list_box_get_adjustment (GTK_LIST_BOX (host.list)), 120);
  spin (100);
  check_state (&host);

  for (int i = 0; i < 2; i++) {
    gtk_window_set_default_size (GTK_WINDOW (host.window), 360, 700);
    spin (900);
    g_assert_true (in_sheet (&host));
    g_assert_false (in_popover (&host));
    g_assert_true (gtk_widget_get_mapped (priel_adaptive_pane_get_close_button (host.pane)));
    check_state (&host);

    gtk_window_set_default_size (GTK_WINDOW (host.window), 800, 700);
    spin (900);
    g_assert_true (in_popover (&host));
    g_assert_false (in_sheet (&host));
    check_state (&host);
  }

  /* The focus goes back to what opened the pane, however often it moved. */
  priel_adaptive_pane_set_open (host.pane, FALSE);
  g_assert_true (has_focus (&host, host.opener));
  host_done (&host);
}

/* The page with the button goes and comes back. */
static void
test_hidden (void)
{
  Host host;

  host_init (&host, 800);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  gtk_widget_grab_focus (host.entry);
  gtk_widget_set_visible (GTK_WIDGET (host.pane), FALSE);
  spin (100);
  g_assert_false (in_popover (&host));
  g_assert_true (priel_adaptive_pane_get_open (host.pane));
  gtk_widget_set_visible (GTK_WIDGET (host.pane), TRUE);
  spin (300);
  g_assert_true (in_popover (&host));
  g_assert_true (has_focus (&host, host.entry));

  /* Closed while it is away, it has nothing to remember. */
  gtk_widget_set_visible (GTK_WIDGET (host.pane), FALSE);
  spin (100);
  priel_adaptive_pane_set_open (host.pane, FALSE);
  gtk_widget_set_visible (GTK_WIDGET (host.pane), TRUE);
  spin (300);
  g_assert_false (in_popover (&host));
  gtk_widget_grab_focus (host.other);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  g_assert_false (has_focus (&host, host.entry));
  priel_adaptive_pane_set_open (host.pane, FALSE);
  g_assert_true (has_focus (&host, host.other));
  g_assert_cmpuint (host.closed, ==, 0);
  host_done (&host);
}

/* Details without a button: the popover itself has the focus, for the screen reader and for Escape. */
static void
test_nothing_to_focus (void)
{
  Host host;

  host_init (&host, 800);
  priel_adaptive_pane_set_content (host.pane, gtk_label_new ("Low tide at four"));
  gtk_window_set_focus (GTK_WINDOW (host.window), NULL);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  g_assert_true (focus_of (&host) == priel_adaptive_pane_get_popover (host.pane));
  gtk_window_set_default_size (GTK_WINDOW (host.window), 360, 700);
  spin (900);
  g_assert_true (in_sheet (&host));
  g_assert_true (has_focus (&host, priel_adaptive_pane_get_close_button (host.pane)));
  gtk_window_set_default_size (GTK_WINDOW (host.window), 800, 700);
  spin (900);
  g_assert_true (in_popover (&host));
  g_assert_true (focus_of (&host) == priel_adaptive_pane_get_popover (host.pane));
  priel_adaptive_pane_set_open (host.pane, FALSE);
  spin (100);
  g_assert_true (has_focus (&host, host.opener));
  host_done (&host);
}

static void
note_focus (Host *host)
{
  if (has_focus (host, host->entry))
    host->entry_focused++;
}

/* The app says what has the focus first. An entry that would have had it, and with it the on-screen
 * keyboard, never does. */
static void
test_initial_focus (gconstpointer data)
{
  Host       host;
  GtkWidget *content, *row;
  gboolean   popover = g_str_equal (data, "popover");

  host_init (&host, popover ? 800 : 360);
  if (g_str_equal (data, "dialog"))
    priel_adaptive_pane_set_presentation (host.pane, PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
  content = priel_adaptive_pane_get_content (host.pane);
  gtk_box_reorder_child_after (GTK_BOX (content), host.entry, NULL);
  row = GTK_WIDGET (gtk_list_box_get_row_at_index (GTK_LIST_BOX (host.list), 2));
  g_object_set (host.pane, "initial-focus", row, NULL);
  g_signal_connect_swapped (host.window, "notify::focus-widget", G_CALLBACK (note_focus), &host);

  for (int i = 0; i < 2; i++) {
    priel_adaptive_pane_set_open (host.pane, TRUE);
    spin (700);
    g_assert_true (popover ? in_popover (&host) : in_sheet (&host));
    g_assert_true (focus_of (&host) == row);
    /* Only the beginning is the app's. */
    gtk_widget_grab_focus (host.list);
    spin (200);
    g_assert_true (focus_of (&host) == host.list);
    priel_adaptive_pane_set_open (host.pane, FALSE);
    spin (400);
    g_assert_true (has_focus (&host, host.opener));
  }
  g_assert_cmpuint (host.entry_focused, ==, 0);

  /* What cannot have it leaves it to the container. */
  gtk_widget_set_visible (row, FALSE);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (700);
  g_assert_true (has_focus (&host, priel_adaptive_pane_get_toolbar (host.pane)));
  g_assert_false (focus_of (&host) == row);
  priel_adaptive_pane_set_open (host.pane, FALSE);
  spin (400);

  /* And one that is gone is forgotten. */
  gtk_list_box_remove (GTK_LIST_BOX (host.list), row);
  g_object_get (host.pane, "initial-focus", &row, NULL);
  g_assert_null (row);
  host_done (&host);
}

static void
close_on_focus (Host *host)
{
  if (has_focus (host, priel_adaptive_pane_get_toolbar (host->pane)))
    priel_adaptive_pane_set_open (host->pane, FALSE);
}

/* An app that closes the pane as soon as something in it has the focus gets a closed pane. */
static void
test_closed_by_the_focus (gconstpointer data)
{
  Host host;

  host_init (&host, g_str_equal (data, "popover") ? 800 : 360);
  g_object_set (host.pane, "initial-focus", host.entry, NULL);
  g_signal_connect_swapped (host.window, "notify::focus-widget", G_CALLBACK (close_on_focus), &host);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (700);
  g_assert_false (priel_adaptive_pane_get_open (host.pane));
  g_assert_false (in_popover (&host));
  g_assert_false (in_sheet (&host));
  g_assert_true (has_focus (&host, host.opener));
  host_done (&host);
}

/* From inline, where opening moves no focus, into a place that needs one. */
static void
test_initial_focus_crossing (void)
{
  Host       host;
  GtkWidget *row;

  host_init (&host, 800);
  priel_adaptive_pane_set_presentation (host.pane, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  row = GTK_WIDGET (gtk_list_box_get_row_at_index (GTK_LIST_BOX (host.list), 2));
  g_object_set (host.pane, "initial-focus", row, NULL);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  g_assert_true (has_focus (&host, host.opener));
  priel_adaptive_pane_set_presentation (host.pane, PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET);
  spin (700);
  g_assert_true (focus_of (&host) == row);
  host_done (&host);
}

static void
test_pointing_to (void)
{
  Host         host;
  GdkRectangle rect = { 3, 4, 5, 6 }, is;
  GtkPopover  *popover;

  host_init (&host, 800);
  g_assert_false (priel_adaptive_pane_get_pointing_to (host.pane, &is));
  priel_adaptive_pane_set_pointing_to (host.pane, &rect);
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (200);
  popover = GTK_POPOVER (priel_adaptive_pane_get_popover (host.pane));
  g_assert_true (gtk_popover_get_pointing_to (popover, &is));
  g_assert_true (gdk_rectangle_equal (&rect, &is));
  priel_adaptive_pane_set_pointing_to (host.pane, NULL);
  g_assert_false (gtk_popover_get_pointing_to (popover, &is));
  g_assert_false (priel_adaptive_pane_get_pointing_to (host.pane, &is));
  host_done (&host);
}

#ifdef INJECT_PROGRAM
#define ESCAPE "0xff1b"

static void
exited_cb (GObject *source, GAsyncResult *result, gpointer done)
{
  g_autoptr (GError) error = NULL;

  g_subprocess_wait_check_finish (G_SUBPROCESS (source), result, &error);
  g_assert_no_error (error);
  *(gboolean *) done = TRUE;
}

static void
inject (const char *const *argv)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GSubprocess) process = g_subprocess_newv (argv, G_SUBPROCESS_FLAGS_NONE, &error);
  gboolean done = FALSE;

  g_assert_no_error (error);
  g_subprocess_wait_check_async (process, NULL, exited_cb, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  spin (300);
}

/* What a person does to close it, with the pane around more than the button. */
static void
test_person (gconstpointer how)
{
  Host host;

  host_init (&host, 800);
  if (g_str_equal (how, "escape-elsewhere"))
    gtk_widget_grab_focus (host.other);
  /* Seen with mutter 51.2: after a key in the window of the case before, a popup here is dismissed at
   * once until this window has had an input. A Shift does nothing else. */
  inject ((const char *const[]){ INJECT_PROGRAM, "--keys", "0xffe1", NULL });
  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  g_assert_true (in_popover (&host));

  if (g_str_equal (how, "outside"))
    inject ((const char *const[]){ INJECT_PROGRAM, "--click", "272", "40", "650", NULL });
  else
    inject ((const char *const[]){ INJECT_PROGRAM, "--keys", ESCAPE, NULL });

  g_assert_false (in_popover (&host));
  g_assert_false (priel_adaptive_pane_get_open (host.pane));
  g_assert_cmpuint (host.closed, ==, 1);
  g_assert_true (has_focus (&host, g_str_equal (how, "escape-elsewhere") ? host.other : host.opener));

  priel_adaptive_pane_set_open (host.pane, TRUE);
  spin (300);
  g_assert_true (in_popover (&host));
  host_done (&host);
}
#endif

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
#ifdef INJECT_PROGRAM
  priel_test_hold_keyboard ();
#endif
  g_test_add_func ("/pane-popover/open", test_open);
  g_test_add_func ("/pane-popover/open-early", test_open_early);
  g_test_add_func ("/pane-popover/crossing", test_crossing);
  g_test_add_func ("/pane-popover/hidden", test_hidden);
  g_test_add_func ("/pane-popover/nothing-to-focus", test_nothing_to_focus);
  g_test_add_func ("/pane-popover/pointing-to", test_pointing_to);
  g_test_add_data_func ("/pane-popover/initial-focus/popover", "popover", test_initial_focus);
  g_test_add_data_func ("/pane-popover/initial-focus/sheet", "sheet", test_initial_focus);
  g_test_add_data_func ("/pane-popover/initial-focus/dialog", "dialog", test_initial_focus);
  g_test_add_func ("/pane-popover/initial-focus/crossing", test_initial_focus_crossing);
  g_test_add_data_func ("/pane-popover/closed-by-the-focus/popover", "popover", test_closed_by_the_focus);
  g_test_add_data_func ("/pane-popover/closed-by-the-focus/sheet", "sheet", test_closed_by_the_focus);
#ifdef INJECT_PROGRAM
  g_test_add_data_func ("/pane-popover/closes/escape", "escape", test_person);
  g_test_add_data_func ("/pane-popover/closes/escape-elsewhere", "escape-elsewhere", test_person);
  g_test_add_data_func ("/pane-popover/closes/outside", "outside", test_person);
#endif
  return g_test_run ();
}
