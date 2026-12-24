/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielAdaptivePane in a real window: the geometry table of docs/design/adaptive-pane.md at 100 %
 * and 200 % text, and the crossing of the breakpoints while open (focus kept, no `closed`, no
 * empty dialog frame, no allocation warning on the first inline open). */

#include <adwaita.h>
#include <priel.h>

#include "priel-adaptive-pane-private.h"
#include "priel-test-log.h"

typedef struct
{
  GtkWidget         *window;
  PrielAdaptivePane *pane;
  GtkWidget         *first_row;
  guint              closed;
} Host;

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
on_closed (PrielAdaptivePane *pane G_GNUC_UNUSED,
           Host                   *host)
{
  host->closed++;
}

static void
add_breakpoint (Host                         *host,
                const char                   *condition,
                PrielAdaptivePanePresentation presentation)
{
  AdwBreakpoint *breakpoint = adw_breakpoint_new (adw_breakpoint_condition_parse (condition));
  GValue         value = G_VALUE_INIT;

  g_value_init (&value, PRIEL_TYPE_ADAPTIVE_PANE_PRESENTATION);
  g_value_set_enum (&value, presentation);
  adw_breakpoint_add_setter (breakpoint, G_OBJECT (host->pane), "presentation", &value);
  g_value_unset (&value);
  adw_window_add_breakpoint (ADW_WINDOW (host->window), breakpoint);
}

static Host *
host_new (int width,
          int height,
          int rows)
{
  Host      *host = g_new0 (Host, 1);
  GtkWidget *scrolled = gtk_scrolled_window_new ();
  GtkWidget *list = gtk_list_box_new ();

  host->window = adw_window_new ();
  host->pane = PRIEL_ADAPTIVE_PANE (priel_adaptive_pane_new ());
  g_signal_connect (host->pane, "closed", G_CALLBACK (on_closed), host);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scrolled), TRUE);
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_widget_set_valign (list, GTK_ALIGN_START);
  gtk_widget_set_margin_top (list, 12);
  gtk_widget_set_margin_bottom (list, 12);
  gtk_widget_set_margin_start (list, 12);
  gtk_widget_set_margin_end (list, 12);
  gtk_widget_add_css_class (list, "boxed-list");
  for (int i = 1; i <= rows; i++) {
    g_autofree char *title = g_strdup_printf ("Mooring %d", i);
    GtkWidget       *row = adw_action_row_new ();

    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
    gtk_list_box_append (GTK_LIST_BOX (list), row);
    if (i == 1)
      host->first_row = row;
  }
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), list);

  priel_adaptive_pane_set_child (host->pane, gtk_label_new ("Harbour"));
  priel_adaptive_pane_set_content (host->pane, scrolled);
  priel_adaptive_pane_set_title (host->pane, "Berth 12");
  add_breakpoint (host, "min-width: 600sp", PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
  add_breakpoint (host, "min-width: 1024sp", PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);

  adw_window_set_content (ADW_WINDOW (host->window), GTK_WIDGET (host->pane));
  gtk_window_set_default_size (GTK_WINDOW (host->window), width, height);
  gtk_window_present (GTK_WINDOW (host->window));
  spin (500);
  return host;
}

static void
host_free (Host *host)
{
  gtk_window_destroy (GTK_WINDOW (host->window));
  spin (200);
  g_free (host);
}

static void
resize (Host *host,
        int   width,
        int   height)
{
  gtk_window_set_default_size (GTK_WINDOW (host->window), width, height);
  spin (700);
}

static GtkWidget *
toolbar (Host *host)
{
  return priel_adaptive_pane_get_toolbar (host->pane);
}

static gboolean
in_dialog (Host *host)
{
  return priel_adaptive_pane_get_dialog (host->pane) != NULL;
}

/* ---- geometry ---- */

/* The spec's 34 x 34 is the button with its 5 px margins: the header's end box around it. The
 * button itself is 24 x 24 inside. */
static void
check_close_button (Host *host)
{
  GtkWidget      *button = priel_adaptive_pane_get_close_button (host->pane);
  GtkWidget      *box = gtk_widget_get_parent (button);
  graphene_rect_t b;

  g_assert_cmpint (gtk_widget_get_width (box), ==, 34);
  g_assert_cmpint (gtk_widget_get_height (box), ==, 34);
  g_assert_cmpint (gtk_widget_get_width (button), ==, 24);
  g_assert_true (gtk_widget_compute_bounds (box, toolbar (host), &b));
  g_assert_cmpint ((int) b.origin.y, ==, 6);
  g_assert_cmpint ((int) (gtk_widget_get_width (toolbar (host)) - b.origin.x - b.size.width), ==, 6);
}

static void
test_inline (void)
{
  Host *host = host_new (1024, 600, 4);

  g_assert_cmpint (priel_adaptive_pane_get_presentation (host->pane), ==, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (300);

  g_assert_false (in_dialog (host));
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 360);
  g_assert_cmpint (gtk_widget_get_width (priel_adaptive_pane_get_child (host->pane)), ==, 664);
  check_close_button (host);

  /* Opening inline moves no focus. */
  {
    GtkWidget *focus = gtk_window_get_focus (GTK_WINDOW (host->window));

    g_assert_true (focus == NULL || !gtk_widget_is_ancestor (focus, toolbar (host)));
  }
  host_free (host);
}

static void
test_dialog (void)
{
  Host           *host = host_new (800, 700, 4);
  graphene_rect_t b;

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);

  g_assert_true (in_dialog (host));
  g_assert_cmpint (adw_dialog_get_presentation_mode (priel_adaptive_pane_get_dialog (host->pane)), ==, ADW_DIALOG_AUTO);
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 360);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 289);
  g_assert_true (gtk_widget_compute_bounds (toolbar (host), host->window, &b));
  g_assert_cmpint ((int) b.origin.x, ==, 220);
  check_close_button (host);
  host_free (host);
}

static void
test_dialog_long (void)
{
  Host *host = host_new (800, 700, 40);

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 660);
  host_free (host);
}

static void
test_sheet (void)
{
  Host           *host = host_new (360, 720, 4);
  graphene_rect_t b;

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);

  g_assert_true (in_dialog (host));
  g_assert_cmpint (adw_dialog_get_presentation_mode (priel_adaptive_pane_get_dialog (host->pane)), ==, ADW_DIALOG_BOTTOM_SHEET);
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 360);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 289);
  g_assert_true (gtk_widget_compute_bounds (toolbar (host), host->window, &b));
  g_assert_cmpint ((int) b.origin.y, ==, 431);
  check_close_button (host);
  host_free (host);
}

static void
test_sheet_599 (void)
{
  Host           *host = host_new (599, 720, 4);
  graphene_rect_t b;

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);
  g_assert_true (gtk_widget_compute_bounds (toolbar (host), host->window, &b));
  g_assert_cmpint ((int) b.origin.x, ==, 120);
  g_assert_cmpint ((int) b.size.width, ==, 360);
  host_free (host);
}

static void
test_sheet_long (void)
{
  Host *host = host_new (360, 720, 40);

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 690);
  resize (host, 360, 294);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 264);
  host_free (host);
}

/* A search that finds more, or less, while the pane is open: the height goes along, the width stays. */
static void
test_follows_content (gconstpointer data)
{
  int             width = GPOINTER_TO_INT (data);
  Host           *host = host_new (width, 720, 4);
  GtkWidget      *list = gtk_widget_get_parent (host->first_row);
  GtkWidget      *wide = adw_action_row_new ();
  graphene_rect_t b;

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 289);

  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (wide), "A mooring with a name that is much longer than the pane is wide");
  adw_action_row_set_title_lines (ADW_ACTION_ROW (wide), 1);
  gtk_list_box_append (GTK_LIST_BOX (list), wide);
  spin (300);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 289 + 55);
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 360);
  g_assert_true (gtk_widget_compute_bounds (toolbar (host), host->window, &b));
  if (width == 360)
    g_assert_cmpint ((int) (b.origin.y + b.size.height), ==, 720);

  gtk_widget_set_visible (wide, FALSE);
  gtk_widget_set_visible (host->first_row, FALSE);
  spin (300);
  g_assert_cmpint (gtk_widget_get_height (toolbar (host)), ==, 289 - 55);
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 360);
  g_assert_cmpuint (host->closed, ==, 0);
  host_free (host);
}

/* A short landscape window (a phone on its side, 780 x 360 and a little less): AdwDialog turns
 * AUTO into a bottom sheet there, and the pane must still lie wholly inside the window. */
static void
check_inside_window (Host *host)
{
  graphene_rect_t b;
  int             width = gtk_widget_get_width (host->window);
  int             height = gtk_widget_get_height (host->window);

  g_assert_true (in_dialog (host));
  g_assert_true (gtk_widget_compute_bounds (toolbar (host), host->window, &b));
  g_assert_cmpfloat (b.origin.x, >=, 0);
  g_assert_cmpfloat (b.origin.y, >=, 0);
  g_assert_cmpfloat (b.origin.x + b.size.width, <=, width);
  g_assert_cmpfloat (b.origin.y + b.size.height, <=, height);
  /* The header and some of the content are there, not only the header. */
  g_assert_cmpfloat (b.size.height, >=, 100);
}

static void
test_landscape (void)
{
  int heights[] = { 360, 340 };
  int rows[] = { 4, 40 };

  for (guint i = 0; i < G_N_ELEMENTS (heights); i++) {
    for (guint j = 0; j < G_N_ELEMENTS (rows); j++) {
      Host *host = host_new (780, heights[i], rows[j]);

      priel_adaptive_pane_set_open (host->pane, TRUE);
      spin (1200);
      check_inside_window (host);
      host_free (host);
    }
  }
}

static void
test_200 (void)
{
  Host *host;

  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 2 * 96 * 1024, NULL);
  host = host_new (1024, 700, 4);

  /* 1024 px is 512 sp at 200 %: the sheet. */
  g_assert_cmpint (priel_adaptive_pane_get_presentation (host->pane), ==, PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET);
  resize (host, 1600, 700);
  g_assert_cmpint (priel_adaptive_pane_get_presentation (host->pane), ==, PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
  /* The default headless monitor is 1920 px wide: 960 sp, still a dialog. The inline row at 200 %
   * needs 2048 px; test_200_inline measures it on a wider monitor. */
  resize (host, 1920, 700);
  g_assert_cmpint (priel_adaptive_pane_get_presentation (host->pane), ==, PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (500);
  check_close_button (host);
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 720);

  host_free (host);
  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", -1, NULL);
}

/* ---- crossing ---- */

static void
check_crossing (Host                         *host,
                int                           width,
                PrielAdaptivePanePresentation expected)
{
  GtkWidget *focus;

  resize (host, width, 700);
  g_assert_cmpint (priel_adaptive_pane_get_presentation (host->pane), ==, expected);
  g_assert_true (priel_adaptive_pane_get_open (host->pane));
  g_assert_cmpuint (host->closed, ==, 0);
  g_assert_cmpint (in_dialog (host), ==, expected != PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  g_assert_true (gtk_widget_get_parent (toolbar (host)) != NULL);
  g_assert_true (gtk_widget_get_mapped (toolbar (host)));

  focus = gtk_window_get_focus (GTK_WINDOW (host->window));
  if (!focus && in_dialog (host))
    focus = adw_dialog_get_focus (priel_adaptive_pane_get_dialog (host->pane));
  g_assert_true (focus == host->first_row);
}

static void
test_crossing (void)
{
  Host *host = host_new (1100, 700, 4);

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (300);
  g_assert_true (gtk_widget_grab_focus (host->first_row));
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (host->window)) == host->first_row);

  /* down: inline -> dialog -> sheet, then up again */
  check_crossing (host, 800, PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
  check_crossing (host, 400, PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET);
  check_crossing (host, 800, PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
  check_crossing (host, 1100, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  check_crossing (host, 400, PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET);
  check_crossing (host, 1100, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);

  /* The person's close is the one that emits. */
  g_signal_emit_by_name (priel_adaptive_pane_get_close_button (host->pane), "clicked");
  g_assert_false (priel_adaptive_pane_get_open (host->pane));
  g_assert_cmpuint (host->closed, ==, 1);
  host_free (host);
}

/* A breakpoint of the window that leaves the pane where it is, as when a phone is turned: what has the
 * focus keeps it, and an entry its cursor and its selection. */
static void
test_breakpoint_keeps_focus (gconstpointer data)
{
  const int *widths = data;
  Host      *host = host_new (widths[0], 720, 4);
  GtkWidget *entry = gtk_entry_new (), *text;
  int        from, to;

  priel_adaptive_pane_set_content (host->pane, entry);
  if (widths[2])
    add_breakpoint (host, "min-width: 1200sp", PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  else
    adw_window_add_breakpoint (ADW_WINDOW (host->window), adw_breakpoint_new (adw_breakpoint_condition_parse ("min-width: 450sp")));
  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);
  gtk_editable_set_text (GTK_EDITABLE (entry), "Mooring");
  gtk_widget_grab_focus (entry);
  gtk_editable_select_region (GTK_EDITABLE (entry), 1, 4);
  text = gtk_window_get_focus (GTK_WINDOW (host->window));
  g_assert_true (gtk_widget_is_ancestor (text, entry));

  for (int i = 0; i < 4; i++) {
    resize (host, widths[(i + 1) % 2], 720);
    g_assert_true (gtk_window_get_focus (GTK_WINDOW (host->window)) == text);
    g_assert_true (gtk_editable_get_selection_bounds (GTK_EDITABLE (entry), &from, &to));
    g_assert_cmpint (from, ==, 1);
    g_assert_cmpint (to, ==, 4);
    g_assert_cmpint (gtk_editable_get_position (GTK_EDITABLE (entry)), ==, 4);
  }
  g_assert_cmpuint (host->closed, ==, 0);
  host_free (host);
}

static void
test_no_empty_frame (void)
{
  Host      *host = host_new (800, 700, 4);
  AdwDialog *dialog;

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (600);
  dialog = priel_adaptive_pane_get_dialog (host->pane);
  g_assert_nonnull (dialog);
  g_object_ref (dialog);

  resize (host, 1100, 700);
  /* The dialog is gone from the screen at once, not after its fade. */
  g_assert_false (gtk_widget_get_mapped (GTK_WIDGET (dialog)));
  g_assert_null (adw_dialog_get_child (dialog));
  g_assert_cmpuint (host->closed, ==, 0);
  g_object_unref (dialog);
  host_free (host);
}

static void
test_host_close_is_silent (void)
{
  Host *host = host_new (800, 700, 4);

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (600);
  priel_adaptive_pane_set_open (host->pane, FALSE);
  spin (600);
  g_assert_false (in_dialog (host));
  g_assert_cmpuint (host->closed, ==, 0);

  /* Reopening inline works after a silent close. */
  resize (host, 1100, 700);
  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (300);
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 360);
  host_free (host);
}

/* The first inline open logs no allocation warning: the test's fatal warnings turn one into an
 * abort. */
static void
test_first_inline_open (void)
{
  for (int i = 0; i < 3; i++) {
    Host *host = host_new (1100, 700, 4);

    priel_adaptive_pane_set_open (host->pane, TRUE);
    spin (600);
    g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 360);
    host_free (host);
  }
}

static void
test_defaults (void)
{
  GtkWidget *pane = g_object_ref_sink (priel_adaptive_pane_new ());

  g_assert_cmpint (priel_adaptive_pane_get_presentation (PRIEL_ADAPTIVE_PANE (pane)), ==, PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET);
  g_assert_false (priel_adaptive_pane_get_open (PRIEL_ADAPTIVE_PANE (pane)));
  g_assert_cmpstr (priel_adaptive_pane_get_title (PRIEL_ADAPTIVE_PANE (pane)), ==, "");
  g_object_unref (pane);
}

/* docs/design/adaptive-pane.md, "Large text": inline starts at 2048 px, the pane doubles to 720 px
 * and the header keeps its 34 px close button. Needs a monitor at least that wide, so meson runs
 * it alone under its own headless-run --size; under the default monitor it skips. */
static void
test_200_inline (void)
{
  GListModel  *monitors = gdk_display_get_monitors (gdk_display_get_default ());
  GdkMonitor  *monitor = g_list_model_get_item (monitors, 0);
  GdkRectangle area;
  Host        *host;

  gdk_monitor_get_geometry (monitor, &area);
  g_object_unref (monitor);
  if (area.width < 2048) {
    g_test_skip ("needs a monitor at least 2048 px wide");
    return;
  }

  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 2 * 96 * 1024, NULL);
  host = host_new (2046, 700, 4);
  g_assert_cmpint (priel_adaptive_pane_get_presentation (host->pane), ==, PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG);
  resize (host, 2048, 700);
  g_assert_cmpint (priel_adaptive_pane_get_presentation (host->pane), ==, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (300);

  g_assert_false (in_dialog (host));
  g_assert_cmpint (gtk_widget_get_width (toolbar (host)), ==, 720);
  g_assert_cmpint (gtk_widget_get_width (priel_adaptive_pane_get_child (host->pane)), ==, 2048 - 720);
  check_close_button (host);

  host_free (host);
  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", -1, NULL);
}

/* ---- closing ---- */

/* How long the toolbar view stays on screen after a close, up to 1 s. */
static guint
frames_on_screen (Host *host)
{
  guint n = 0;

  for (int i = 0; i < 100; i++) {
    spin (10);
    if (gtk_widget_get_mapped (toolbar (host)))
      n++;
  }
  return n;
}

/* The dialog and the sheet leave with their own animation and with their content, whoever closes. */
static void
test_close_animates (gconstpointer data)
{
  gboolean by_person = g_str_has_suffix (data, "button");
  Host    *host = host_new (g_str_has_prefix (data, "sheet") ? 400 : 800, 700, 4);

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (600);
  g_assert_true (gtk_widget_get_mapped (toolbar (host)));
  if (by_person)
    g_signal_emit_by_name (priel_adaptive_pane_get_close_button (host->pane), "clicked");
  else
    priel_adaptive_pane_set_open (host->pane, FALSE);
  g_assert_false (priel_adaptive_pane_get_open (host->pane));
  g_assert_cmpuint (frames_on_screen (host), >=, 5);
  g_assert_false (gtk_widget_get_mapped (toolbar (host)));
  g_assert_null (gtk_widget_get_parent (toolbar (host)));
  g_assert_false (in_dialog (host));
  g_assert_cmpuint (host->closed, ==, by_person ? 1 : 0);
  host_free (host);
}

/* Opened again while it still leaves, it shows, in any place. */
static void
test_reopen_while_closing (gconstpointer data)
{
  gboolean inl = GPOINTER_TO_INT (data);
  Host    *host = host_new (800, 700, 4);

  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (600);
  priel_adaptive_pane_set_open (host->pane, FALSE);
  spin (40);
  if (inl)
    priel_adaptive_pane_set_presentation (host->pane, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (800);
  g_assert_true (priel_adaptive_pane_get_open (host->pane));
  g_assert_true (gtk_widget_get_mapped (toolbar (host)));
  g_assert_cmpint (in_dialog (host), ==, !inl);
  g_assert_cmpuint (host->closed, ==, 0);
  host_free (host);
}

/* Opened as a dialog and closed inline, the pane gives the focus back to what opened it. */
static void
test_focus_goes_back (void)
{
  Host      *host = host_new (800, 700, 4);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *opener = gtk_button_new_with_label ("Open");

  gtk_box_append (GTK_BOX (box), gtk_button_new_with_label ("First"));
  gtk_box_append (GTK_BOX (box), opener);
  priel_adaptive_pane_set_child (host->pane, box);
  spin (100);
  g_assert_true (gtk_widget_grab_focus (opener));
  priel_adaptive_pane_set_open (host->pane, TRUE);
  spin (600);
  resize (host, 1100, 700);
  g_assert_false (in_dialog (host));
  g_assert_true (gtk_widget_grab_focus (host->first_row));
  priel_adaptive_pane_set_open (host->pane, FALSE);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (host->window)) == opener);
  host_free (host);
}

/* The app may let go of the pane as soon as it hears that it closed. */
static void
drop_pane (PrielAdaptivePane **pane)
{
  g_clear_object (pane);
}

static void
test_dropped_while_closing (gconstpointer signal)
{
  PrielAdaptivePane *pane = g_object_ref_sink (PRIEL_ADAPTIVE_PANE (priel_adaptive_pane_new ()));

  priel_adaptive_pane_set_presentation (pane, PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE);
  priel_adaptive_pane_set_open (pane, TRUE);
  g_signal_connect_data (pane, signal, G_CALLBACK (drop_pane), &pane, NULL, G_CONNECT_SWAPPED);
  g_signal_emit_by_name (priel_adaptive_pane_get_close_button (pane), "clicked");
  g_assert_null (pane);
}

int
main (int   argc,
      char *argv[])
{
  static const int sheet[] = { 360, 500, 0 }, inline_pane[] = { 1100, 1300, 1 };

  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/adaptive-pane-display/defaults", test_defaults);
  g_test_add_func ("/adaptive-pane-display/inline", test_inline);
  g_test_add_func ("/adaptive-pane-display/dialog", test_dialog);
  g_test_add_func ("/adaptive-pane-display/dialog-long", test_dialog_long);
  g_test_add_func ("/adaptive-pane-display/sheet", test_sheet);
  g_test_add_func ("/adaptive-pane-display/sheet-599", test_sheet_599);
  g_test_add_func ("/adaptive-pane-display/sheet-long", test_sheet_long);
  g_test_add_data_func ("/adaptive-pane-display/breakpoint-keeps-focus/sheet", sheet, test_breakpoint_keeps_focus);
  g_test_add_data_func ("/adaptive-pane-display/breakpoint-keeps-focus/inline", inline_pane, test_breakpoint_keeps_focus);
  g_test_add_data_func ("/adaptive-pane-display/follows-content/sheet", GINT_TO_POINTER (360), test_follows_content);
  g_test_add_data_func ("/adaptive-pane-display/follows-content/dialog", GINT_TO_POINTER (800), test_follows_content);
  g_test_add_func ("/adaptive-pane-display/landscape", test_landscape);
  g_test_add_func ("/adaptive-pane-display/200", test_200);
  g_test_add_func ("/adaptive-pane-display/200-inline", test_200_inline);
  g_test_add_func ("/adaptive-pane-display/crossing", test_crossing);
  g_test_add_func ("/adaptive-pane-display/no-empty-frame", test_no_empty_frame);
  g_test_add_func ("/adaptive-pane-display/host-close", test_host_close_is_silent);
  g_test_add_func ("/adaptive-pane-display/first-inline-open", test_first_inline_open);
  g_test_add_data_func ("/adaptive-pane-display/close-animates/dialog-app", "dialog-app", test_close_animates);
  g_test_add_data_func ("/adaptive-pane-display/close-animates/dialog-button", "dialog-button", test_close_animates);
  g_test_add_data_func ("/adaptive-pane-display/close-animates/sheet-app", "sheet-app", test_close_animates);
  g_test_add_data_func ("/adaptive-pane-display/close-animates/sheet-button", "sheet-button", test_close_animates);
  g_test_add_data_func ("/adaptive-pane-display/reopen-while-closing/dialog", GINT_TO_POINTER (0), test_reopen_while_closing);
  g_test_add_data_func ("/adaptive-pane-display/reopen-while-closing/inline", GINT_TO_POINTER (1), test_reopen_while_closing);
  g_test_add_func ("/adaptive-pane-display/focus-goes-back", test_focus_goes_back);
  g_test_add_data_func ("/adaptive-pane-display/dropped-while-closing/closed", "closed", test_dropped_while_closing);
  g_test_add_data_func ("/adaptive-pane-display/dropped-while-closing/notify", "notify::open", test_dropped_while_closing);
  return g_test_run ();
}
