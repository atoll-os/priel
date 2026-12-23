/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The whole keyboard path of docs/design/selection-mode.md ("Pointer and keyboard") on a
 * GtkListView and on a GtkListBox, with keys injected through the private compositor
 * (bench/inject --keys): a movement key selects nothing, Shift+Down enters and extends, Space
 * toggles, Ctrl+A selects all, Ctrl+Shift+A none, Escape leaves. */

#include <adwaita.h>
#include <priel.h>

#include "priel-selection-check-private.h"
#include "priel-selection-gesture-private.h"
#include "priel-test-inject.h"
#include "priel-test-log.h"

#define N_ROWS 30

#define K_SHIFT "0xffe1"
#define K_CTRL "0xffe3"
#define K_UP "0xff52"
#define K_DOWN "0xff54"
#define K_SPACE "0x20"
#define K_A "0x61"
#define K_ESC "0xff1b"

typedef struct
{
  GtkWidget             *window, *list;
  PrielSelectionGesture *gesture;
} Fixture;

static void
setup_item (GtkListItemFactory *factory G_GNUC_UNUSED,
            GtkListItem                *item,
            gpointer data               G_GNUC_UNUSED)
{
  GtkWidget *grid = gtk_grid_new ();

  gtk_widget_set_size_request (grid, -1, 48);
  gtk_grid_attach (GTK_GRID (grid), priel_selection_check_new (), 0, 0, 1, 1);
  gtk_grid_attach (GTK_GRID (grid), gtk_label_new ("Row"), 1, 0, 1, 1);
  gtk_list_item_set_child (item, grid);
}

static void
fixture_init (Fixture *f,
              gboolean view)
{
  GtkWidget *scroll = gtk_scrolled_window_new ();

  f->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (f->window), 360, 400);
  if (view) {
    GtkStringList      *strings = gtk_string_list_new (NULL);
    GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();

    for (guint i = 0; i < N_ROWS; i++)
      gtk_string_list_append (strings, "Row");
    g_signal_connect (factory, "setup", G_CALLBACK (setup_item), NULL);
    f->list = gtk_list_view_new (GTK_SELECTION_MODEL (gtk_multi_selection_new (G_LIST_MODEL (strings))), factory);
  } else {
    f->list = gtk_list_box_new ();
    gtk_list_box_set_selection_mode (GTK_LIST_BOX (f->list), GTK_SELECTION_NONE);
    for (guint i = 0; i < N_ROWS; i++) {
      GtkWidget *grid = gtk_grid_new ();

      gtk_widget_set_size_request (grid, -1, 48);
      gtk_grid_attach (GTK_GRID (grid), priel_selection_check_new (), 0, 0, 1, 1);
      gtk_grid_attach (GTK_GRID (grid), gtk_label_new ("Row"), 1, 0, 1, 1);
      gtk_list_box_append (GTK_LIST_BOX (f->list), grid);
    }
  }
  f->gesture = priel_selection_gesture_new ();
  priel_selection_gesture_set_list (f->gesture, f->list);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), f->list);
  gtk_window_set_child (GTK_WINDOW (f->window), scroll);
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 300 && !(gtk_widget_get_mapped (f->list) && gtk_widget_get_first_child (f->list)); i++)
    priel_test_inject_spin (10);
  priel_test_inject_spin (500);
}

static void
key (const char *chord)
{
  GError      *error = NULL;
  gboolean     done = FALSE;
  GSubprocess *proc = g_subprocess_new (G_SUBPROCESS_FLAGS_NONE, &error, "python3", INJECT_PROGRAM, "--keys", chord, NULL);

  g_assert_no_error (error);
  g_subprocess_wait_async (proc, NULL, priel_test_inject_flag, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_true (g_subprocess_get_successful (proc));
  priel_test_inject_spin (300);
  g_object_unref (proc);
}

static guint
n (Fixture *f)
{
  return priel_selection_gesture_get_n_selected (f->gesture);
}

static gboolean
active (Fixture *f)
{
  return priel_selection_gesture_get_active (f->gesture);
}

static void
test_keyboard_path (gconstpointer data)
{
  Fixture    f;
  GtkWidget *row;
  guint      before;

  fixture_init (&f, GPOINTER_TO_INT (data));
  row = gtk_widget_get_first_child (f.list);
  g_assert_true (gtk_widget_grab_focus (row));
  priel_test_inject_spin (200);

  /* A movement key moves the focus and selects nothing. */
  key (K_DOWN);
  g_assert_false (active (&f));
  g_assert_cmpuint (n (&f), ==, 0);

  /* Shift+Down enters with the focused row as the anchor and extends. */
  key (K_SHIFT "+" K_DOWN);
  g_assert_true (active (&f));
  g_assert_cmpuint (n (&f), >=, 2);
  before = n (&f);
  key (K_SHIFT "+" K_DOWN);
  g_assert_cmpuint (n (&f), ==, before + 1);

  /* Space toggles the focused row. */
  before = n (&f);
  key (K_SPACE);
  g_assert_cmpuint (n (&f), !=, before);
  g_assert_true (active (&f));

  /* Ctrl+A selects every row, Ctrl+Shift+A none, and the mode stays on. */
  key (K_CTRL "+" K_A);
  g_assert_cmpuint (n (&f), ==, N_ROWS);
  key (K_CTRL "+" K_SHIFT "+" K_A);
  g_assert_cmpuint (n (&f), ==, 0);
  g_assert_true (active (&f));

  /* Escape leaves. */
  key (K_ESC);
  g_assert_false (active (&f));
  g_assert_cmpuint (n (&f), ==, 0);

  /* Out of the mode, Ctrl+A enters with everything selected; Escape leaves again. */
  key (K_CTRL "+" K_A);
  g_assert_true (active (&f));
  g_assert_cmpuint (n (&f), ==, N_ROWS);
  key (K_ESC);
  g_assert_false (active (&f));

  g_object_unref (f.gesture);
  gtk_window_destroy (GTK_WINDOW (f.window));
  priel_test_inject_spin (50);
}

static GtkWidget *
nth (Fixture *f,
     guint    i)
{
  GtkWidget *row = gtk_widget_get_first_child (f->list);

  while (i-- > 0)
    row = gtk_widget_get_next_sibling (row);
  return row;
}

static gboolean
selected (Fixture *f,
          guint    i)
{
  return (gtk_widget_get_state_flags (nth (f, i)) & GTK_STATE_FLAG_SELECTED) != 0;
}

static void
focus (GtkWidget *widget)
{
  g_assert_true (gtk_widget_grab_focus (widget));
  priel_test_inject_spin (100);
}

static void
fixture_done (Fixture *f)
{
  g_object_unref (f->gesture);
  gtk_window_destroy (GTK_WINDOW (f->window));
  priel_test_inject_spin (50);
}

/* In the mode a movement key moves the focus and changes nothing, and with Shift it only adds. */
static void
test_moving (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));
  focus (nth (&f, 0));
  key (K_CTRL "+" K_SPACE);
  key (K_DOWN);
  g_assert_cmpuint (n (&f), ==, 1);
  g_assert_true (selected (&f, 0));
  key (K_DOWN);
  key (K_SPACE);
  g_assert_cmpuint (n (&f), ==, 2);
  key (K_DOWN);
  key (K_DOWN);
  key (K_SPACE);
  key (K_SHIFT "+" K_DOWN);
  g_assert_cmpuint (n (&f), ==, 4);
  g_assert_true (selected (&f, 0) && selected (&f, 2) && selected (&f, 4) && selected (&f, 5));
  fixture_done (&f);
}

/* The Select button opens the mode with nothing selected: Shift starts at the focused row. */
static void
test_no_anchor (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));
  focus (nth (&f, 1));
  priel_selection_gesture_set_active (f.gesture, TRUE);
  key (K_SHIFT "+" K_DOWN);
  g_assert_cmpuint (n (&f), ==, 2);
  g_assert_true (selected (&f, 1) && selected (&f, 2));
  fixture_done (&f);
}

/* A range starts at the row toggled last, wherever the range before it ended. */
static void
test_new_anchor (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));
  focus (nth (&f, 2));
  key (K_SHIFT "+" K_DOWN);
  key (K_SHIFT "+" K_DOWN);
  g_assert_cmpuint (n (&f), ==, 3);
  key (K_CTRL "+" K_SHIFT "+" K_A);
  g_assert_cmpuint (n (&f), ==, 0);
  key (K_DOWN);
  key (K_SPACE);
  g_assert_true (selected (&f, 5));
  key (K_SHIFT "+" K_UP);
  g_assert_cmpuint (n (&f), ==, 2);
  g_assert_true (selected (&f, 4) && selected (&f, 5));
  fixture_done (&f);
}

static void
count_click (guint *clicks)
{
  (*clicks)++;
}

/* Outside the mode a button and an entry inside a row keep their keys. */
static void
test_controls (gconstpointer data)
{
  Fixture    f;
  GtkWidget *button = gtk_button_new_with_label ("Play");
  GtkWidget *entry = gtk_entry_new ();
  guint      clicks = 0;
  int        start, end;

  fixture_init (&f, GPOINTER_TO_INT (data));
  gtk_grid_attach (GTK_GRID (gtk_widget_get_first_child (nth (&f, 1))), button, 2, 0, 1, 1);
  gtk_grid_attach (GTK_GRID (gtk_widget_get_first_child (nth (&f, 2))), entry, 2, 0, 1, 1);
  g_signal_connect_swapped (button, "clicked", G_CALLBACK (count_click), &clicks);
  priel_test_inject_spin (200);

  focus (button);
  key (K_SPACE);
  g_assert_cmpuint (clicks, ==, 1);
  g_assert_false (active (&f));

  focus (entry);
  key (K_A);
  key (K_SPACE);
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "a ");
  key (K_CTRL "+" K_A);
  g_assert_false (active (&f));
  g_assert_true (gtk_editable_get_selection_bounds (GTK_EDITABLE (entry), &start, &end));
  g_assert_cmpint (end - start, ==, 2);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_data_func ("/a11y-selection-keys/box", GINT_TO_POINTER (0), test_keyboard_path);
  g_test_add_data_func ("/a11y-selection-keys/view", GINT_TO_POINTER (1), test_keyboard_path);
  g_test_add_data_func ("/a11y-selection-keys/moving/box", GINT_TO_POINTER (0), test_moving);
  g_test_add_data_func ("/a11y-selection-keys/moving/view", GINT_TO_POINTER (1), test_moving);
  g_test_add_data_func ("/a11y-selection-keys/no-anchor/box", GINT_TO_POINTER (0), test_no_anchor);
  g_test_add_data_func ("/a11y-selection-keys/no-anchor/view", GINT_TO_POINTER (1), test_no_anchor);
  g_test_add_data_func ("/a11y-selection-keys/new-anchor/box", GINT_TO_POINTER (0), test_new_anchor);
  g_test_add_data_func ("/a11y-selection-keys/new-anchor/view", GINT_TO_POINTER (1), test_new_anchor);
  g_test_add_data_func ("/a11y-selection-keys/controls/box", GINT_TO_POINTER (0), test_controls);
  g_test_add_data_func ("/a11y-selection-keys/controls/view", GINT_TO_POINTER (1), test_controls);
  return g_test_run ();
}
