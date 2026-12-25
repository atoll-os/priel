/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielContextBin:sheet (docs/design/context-bin.md, "As a sheet"): a finger opens the sheet, everything
 * else the popover, and a menu goes when its row goes. */

#include <adwaita.h>
#include <glib/gstdio.h>
#include <priel.h>

#include "priel-context-bin-private.h"
#include "priel-test-inject.h"
#include "priel-test-log.h"

#define WIDTH 360
#define ROW_Y 40
#define BUTTON_X 330

typedef struct
{
  GtkWidget *window;
  GtkWidget *list;
  GtkWidget *row;
  GtkWidget *bin;
  guint      setups;
  guint      activated;
  guint      replied;
  gboolean   empty_at_setup;
} Fixture;

static void
setup_menu_cb (Fixture *f)
{
  f->setups++;
  g_assert_null (priel_context_bin_get_sheet_dialog (PRIEL_CONTEXT_BIN (f->bin)));
  if (f->empty_at_setup)
    priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (f->bin), NULL);
}

static void
count_cb (guint *count)
{
  (*count)++;
}

static void
reply_cb (GSimpleAction *action G_GNUC_UNUSED, GVariant *parameter G_GNUC_UNUSED, gpointer data)
{
  ((Fixture *) data)->replied++;
}

static void
fixture_init (Fixture *f, gboolean sheet)
{
  static const GActionEntry entries[] = { { .name = "reply", .activate = reply_cb } };
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  g_autoptr (GMenu) menu = g_menu_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *label = gtk_label_new ("Row");
  GtkWidget *button = gtk_button_new_from_icon_name ("view-more-symbolic");

  memset (f, 0, sizeof *f);
  g_menu_append (menu, "Reply", "row.reply");
  g_menu_append (menu, "Nowhere", "row.nowhere");

  gtk_widget_set_hexpand (label, TRUE);
  gtk_widget_set_size_request (box, -1, 80);
  gtk_widget_set_valign (button, GTK_ALIGN_CENTER);
  gtk_actionable_set_action_name (GTK_ACTIONABLE (button), "menu.popup");
  gtk_box_append (GTK_BOX (box), label);
  gtk_box_append (GTK_BOX (box), button);

  f->bin = g_object_new (PRIEL_TYPE_CONTEXT_BIN, "child", box, "menu-model", menu, "sheet", sheet, "sheet-title", "Row", NULL);
  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, 1, f);
  priel_context_bin_add_action_group (PRIEL_CONTEXT_BIN (f->bin), "row", G_ACTION_GROUP (group));
  g_signal_connect_swapped (f->bin, "setup-menu", G_CALLBACK (setup_menu_cb), f);

  f->row = gtk_list_box_row_new ();
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (f->row), f->bin);
  f->list = gtk_list_box_new ();
  gtk_widget_add_css_class (f->list, "flush-rows");
  gtk_widget_set_size_request (f->list, WIDTH, -1);
  gtk_widget_set_halign (f->list, GTK_ALIGN_START);
  gtk_list_box_append (GTK_LIST_BOX (f->list), f->row);
  g_signal_connect_swapped (f->list, "row-activated", G_CALLBACK (count_cb), &f->activated);

  f->window = adw_window_new ();
  adw_window_set_content (ADW_WINDOW (f->window), f->list);
  gtk_window_set_default_size (GTK_WINDOW (f->window), WIDTH, 294);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  priel_test_inject_spin (500);
}

static void
fixture_clear (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
  priel_test_inject_spin (50);
}

static void
touch (int x, guint ms)
{
  g_autofree char *path = g_build_filename (g_get_tmp_dir (), "priel-context-bin-sheet-XXXXXX", NULL);
  g_autofree char *trace = g_strdup_printf ("0 %d %d\n%u %d %d\n", x, ROW_Y, ms, x, ROW_Y);
  int              fd = g_mkstemp (path);

  g_assert_cmpint (fd, >=, 0);
  close (fd);
  g_assert_true (g_file_set_contents (path, trace, -1, NULL));
  priel_test_inject_trace (path, 700);
  g_unlink (path);
}

/* A command of the injector that is no trace. */
static void
input (const char *mode, const char *a, const char *b, const char *c)
{
  const char *argv[] = { "python3", INJECT_PROGRAM, mode, a, b, c, NULL };
  g_autoptr (GError) error = NULL;
  g_autoptr (GSubprocess) proc = g_subprocess_newv (argv, G_SUBPROCESS_FLAGS_NONE, &error);
  gboolean done = FALSE;

  g_assert_no_error (error);
  g_subprocess_wait_async (proc, NULL, priel_test_inject_flag, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_true (g_subprocess_get_successful (proc));
  priel_test_inject_spin (500);
}

static AdwDialog *
sheet (Fixture *f)
{
  return priel_context_bin_get_sheet_dialog (PRIEL_CONTEXT_BIN (f->bin));
}

static void
assert_open (Fixture *f, gboolean as_sheet, gboolean as_popover)
{
  GtkWidget *popover = priel_context_bin_get_popover (PRIEL_CONTEXT_BIN (f->bin));

  g_assert_true (as_sheet == (sheet (f) && gtk_widget_get_mapped (GTK_WIDGET (sheet (f)))));
  g_assert_true (as_popover == (popover && gtk_widget_get_mapped (popover)));
  g_assert_true ((as_sheet || as_popover) == gtk_widget_has_css_class (f->row, "has-open-popup"));
}

static GtkWidget *
find_row (GtkWidget *widget, const char *title)
{
  if (ADW_IS_ACTION_ROW (widget) && g_str_equal (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (widget)), title))
    return widget;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_row (child, title);

    if (found)
      return found;
  }
  return NULL;
}

/* The finger opens it, an item runs the action that the bin was given, and the row is not activated. */
static void
test_long_press (void)
{
  Fixture    f;
  GtkWidget *reply, *nowhere;

  fixture_init (&f, TRUE);
  touch (100, 900);
  assert_open (&f, TRUE, FALSE);
  g_assert_cmpuint (f.setups, ==, 1);
  g_assert_cmpuint (f.activated, ==, 0);
  g_assert_cmpuint (priel_context_bin_get_haptic_count (PRIEL_CONTEXT_BIN (f.bin)), ==, 1);
  g_assert_cmpstr (adw_dialog_get_title (sheet (&f)), ==, "Row");

  reply = find_row (GTK_WIDGET (sheet (&f)), "Reply");
  nowhere = find_row (GTK_WIDGET (sheet (&f)), "Nowhere");
  g_assert_nonnull (reply);
  g_assert_nonnull (nowhere);
  g_assert_true (gtk_widget_get_sensitive (reply));
  g_assert_false (gtk_widget_get_sensitive (nowhere));
  g_assert_true (gtk_widget_activate (reply));
  priel_test_inject_spin (900);
  g_assert_cmpuint (f.replied, ==, 1);
  assert_open (&f, FALSE, FALSE);

  touch (100, 60);
  g_assert_cmpuint (f.activated, ==, 1);
  assert_open (&f, FALSE, FALSE);

  /* And again. */
  touch (100, 900);
  assert_open (&f, TRUE, FALSE);
  g_assert_cmpuint (f.setups, ==, 2);
  priel_context_bin_popdown (PRIEL_CONTEXT_BIN (f.bin));
  priel_test_inject_spin (900);
  assert_open (&f, FALSE, FALSE);
  fixture_clear (&f);
}

static void
test_button_by_finger (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  touch (BUTTON_X, 60);
  assert_open (&f, TRUE, FALSE);
  g_assert_cmpuint (f.setups, ==, 1);
  g_assert_cmpuint (priel_context_bin_get_haptic_count (PRIEL_CONTEXT_BIN (f.bin)), ==, 0);
  fixture_clear (&f);
}

static void
test_button_by_mouse (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  input ("--click", "272", G_STRINGIFY (BUTTON_X), G_STRINGIFY (ROW_Y));
  assert_open (&f, FALSE, TRUE);
  g_assert_cmpuint (f.setups, ==, 1);
  fixture_clear (&f);
}

static void
test_secondary_click (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  input ("--click", "273", "100", G_STRINGIFY (ROW_Y));
  assert_open (&f, FALSE, TRUE);
  fixture_clear (&f);
}

static void
test_menu_key (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  g_assert_true (gtk_widget_grab_focus (f.row));
  input ("--keys", "0xff67", NULL, NULL);
  assert_open (&f, FALSE, TRUE);
  fixture_clear (&f);
}

/* Switched off again, it is the bin it was. */
static void
test_off (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  priel_context_bin_set_sheet (PRIEL_CONTEXT_BIN (f.bin), FALSE);
  touch (100, 900);
  assert_open (&f, FALSE, TRUE);
  g_assert_cmpuint (f.setups, ==, 1);
  fixture_clear (&f);
}

/* The row goes, or shows something without a menu, while its sheet is open. */
static void
test_row_goes (gconstpointer data)
{
  gboolean   remove = GPOINTER_TO_INT (data);
  Fixture    f;
  AdwDialog *dialog;

  fixture_init (&f, TRUE);
  touch (100, 900);
  assert_open (&f, TRUE, FALSE);
  dialog = g_object_ref (sheet (&f));
  g_object_ref (f.row);
  if (remove)
    gtk_list_box_remove (GTK_LIST_BOX (f.list), f.row);
  else
    priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (f.bin), NULL);
  priel_test_inject_spin (900);
  g_assert_false (gtk_widget_get_mapped (GTK_WIDGET (dialog)));
  assert_open (&f, FALSE, FALSE);
  g_object_unref (dialog);
  g_object_unref (f.row);
  fixture_clear (&f);
}

static void
test_empty_at_setup (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  f.empty_at_setup = TRUE;
  touch (100, 900);
  g_assert_cmpuint (f.setups, ==, 1);
  assert_open (&f, FALSE, FALSE);
  g_assert_cmpuint (priel_context_bin_get_haptic_count (PRIEL_CONTEXT_BIN (f.bin)), ==, 0);

  /* Without a menu the bin claims nothing. */
  touch (100, 60);
  g_assert_cmpuint (f.setups, ==, 1);
  g_assert_cmpuint (f.activated, ==, 1);
  fixture_clear (&f);
}

/* The window goes with the sheet in it. */
static void
test_window_goes (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  touch (100, 900);
  assert_open (&f, TRUE, FALSE);
  fixture_clear (&f);
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/context-bin-sheet/long-press", test_long_press);
  g_test_add_func ("/context-bin-sheet/button-by-finger", test_button_by_finger);
  g_test_add_func ("/context-bin-sheet/button-by-mouse", test_button_by_mouse);
  g_test_add_func ("/context-bin-sheet/secondary-click", test_secondary_click);
  g_test_add_func ("/context-bin-sheet/menu-key", test_menu_key);
  g_test_add_func ("/context-bin-sheet/off", test_off);
  g_test_add_data_func ("/context-bin-sheet/row-removed", GINT_TO_POINTER (TRUE), test_row_goes);
  g_test_add_data_func ("/context-bin-sheet/menu-gone", GINT_TO_POINTER (FALSE), test_row_goes);
  g_test_add_func ("/context-bin-sheet/empty-at-setup", test_empty_at_setup);
  g_test_add_func ("/context-bin-sheet/window-goes", test_window_goes);
  return g_test_run ();
}
