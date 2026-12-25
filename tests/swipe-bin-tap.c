/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* A finger on a row whose bin has an action on one side only (docs/design/swipe-bin.md, "The
 * gesture"): a swipe is never a tap, and who else wants the sideways touch still gets it. */

#include <adwaita.h>
#include <glib/gstdio.h>
#include <priel.h>

#include "priel-test-inject.h"
#include "priel-test-log.h"

#define WIDTH 360
#define HEIGHT 294

typedef enum {
  LIST_BOX,
  LIST_VIEW,
  PAGER,
} Kind;

typedef struct
{
  GtkWidget    *window;
  GtkWidget    *list;
  AdwViewStack *stack;
  guint         activated;
  guint         clicked;
  guint         swiped;
} Fixture;

static void
count_cb (guint *count)
{
  (*count)++;
}

static void
swiped_cb (GSimpleAction *action G_GNUC_UNUSED, GVariant *parameter G_GNUC_UNUSED, gpointer data)
{
  ((Fixture *) data)->swiped++;
}

static GtkWidget *
bin_new (Fixture *f)
{
  g_autoptr (PrielSwipeAction) end = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Archive", "icon-name", "folder-symbolic",
                                                   "action-name", "test.swiped", NULL);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *label = gtk_label_new ("Row");
  GtkWidget *button = gtk_button_new_with_label ("Call");

  gtk_widget_set_hexpand (label, TRUE);
  gtk_widget_set_size_request (box, -1, 60);
  g_signal_connect_swapped (button, "clicked", G_CALLBACK (count_cb), &f->clicked);
  gtk_box_append (GTK_BOX (box), label);
  gtk_box_append (GTK_BOX (box), button);
  return g_object_new (PRIEL_TYPE_SWIPE_BIN, "child", box, "end-action", end, NULL);
}

static void
setup_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED, GtkListItem *item, Fixture *f)
{
  gtk_list_item_set_child (item, bin_new (f));
}

static void
fixture_init (Fixture *f, Kind kind)
{
  static const GActionEntry entries[] = { { .name = "swiped", .activate = swiped_cb } };
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  GtkWidget *content;

  memset (f, 0, sizeof *f);
  if (kind == LIST_VIEW) {
    static const char *const rows[] = { "a", "b", "c", NULL };
    GtkListItemFactory      *factory = gtk_signal_list_item_factory_new ();

    g_signal_connect (factory, "setup", G_CALLBACK (setup_cb), f);
    f->list = gtk_list_view_new (GTK_SELECTION_MODEL (gtk_no_selection_new (G_LIST_MODEL (gtk_string_list_new (rows)))), factory);
    gtk_list_view_set_single_click_activate (GTK_LIST_VIEW (f->list), TRUE);
    g_signal_connect_swapped (f->list, "activate", G_CALLBACK (count_cb), &f->activated);
  } else {
    f->list = gtk_list_box_new ();
    for (guint i = 0; i < 3; i++) {
      GtkWidget *row = gtk_list_box_row_new ();

      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), bin_new (f));
      gtk_list_box_append (GTK_LIST_BOX (f->list), row);
    }
    g_signal_connect_swapped (f->list, "row-activated", G_CALLBACK (count_cb), &f->activated);
  }
  content = f->list;
  if (kind == PAGER) {
    f->stack = ADW_VIEW_STACK (adw_view_stack_new ());
    adw_view_stack_add_named (f->stack, gtk_label_new ("Before"), "before");
    adw_view_stack_add_named (f->stack, f->list, "list");
    adw_view_stack_set_visible_child_name (f->stack, "list");
    content = priel_view_pager_new ();
    priel_view_pager_set_stack (PRIEL_VIEW_PAGER (content), f->stack);
  }

  /* The gate's monitor is wider than a phone. */
  gtk_widget_set_size_request (content, WIDTH, -1);
  gtk_widget_set_halign (content, GTK_ALIGN_START);

  f->window = gtk_window_new ();
  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, 1, f);
  gtk_widget_insert_action_group (f->window, "test", G_ACTION_GROUP (group));
  gtk_window_set_decorated (GTK_WINDOW (f->window), FALSE);
  gtk_window_set_default_size (GTK_WINDOW (f->window), WIDTH, HEIGHT);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_set_child (GTK_WINDOW (f->window), content);
  gtk_window_present (GTK_WINDOW (f->window));
  priel_test_inject_spin (500);
}

/* One finger on the first row, from X by DX and on by BACK, 200 ms each. */
static void
touch (Fixture *f, double x, double dx, double back)
{
  g_autofree char *path = g_build_filename (g_get_tmp_dir (), "priel-swipe-bin-tap-XXXXXX", NULL);
  g_autoptr (GString) trace = g_string_new (NULL);
  int t = 0, fd = g_mkstemp (path);

  g_assert_cmpint (fd, >=, 0);
  close (fd);
  f->activated = f->clicked = f->swiped = 0;
  for (int i = 0; i <= 25; i++, t += 8)
    g_string_append_printf (trace, "%d %.1f 30\n", t, x + dx * i / 25);
  for (int i = 1; back != 0 && i <= 25; i++, t += 8)
    g_string_append_printf (trace, "%d %.1f 30\n", t, x + dx + back * i / 25);
  g_assert_true (g_file_set_contents (path, trace->str, -1, NULL));
  priel_test_inject_trace (path, 700);
  g_unlink (path);
  g_test_message ("%.0f%+.0f%+.0f: activated %u, clicked %u, swiped %u", x, dx, back, f->activated, f->clicked, f->swiped);
}

static void
assert_counts (Fixture *f, guint activated, guint clicked, guint swiped)
{
  g_assert_cmpuint (f->activated, ==, activated);
  g_assert_cmpuint (f->clicked, ==, clicked);
  g_assert_cmpuint (f->swiped, ==, swiped);
}

static void
test_row (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));
  touch (&f, 100, 0, 0);
  assert_counts (&f, 1, 0, 0);
  touch (&f, 340, 0, 0);
  assert_counts (&f, 0, 1, 0);
  /* A finger is never quite still. */
  touch (&f, 100, 6, 0);
  assert_counts (&f, 1, 0, 0);

  /* Towards the side without an action, there and back again, and over a button. */
  touch (&f, 80, 180, 0);
  assert_counts (&f, 0, 0, 0);
  touch (&f, 80, 120, -120);
  assert_counts (&f, 0, 0, 0);
  touch (&f, 320, 34, -30);
  assert_counts (&f, 0, 0, 0);

  /* Towards the other side, and the next tap is one. */
  touch (&f, 300, -240, 0);
  assert_counts (&f, 0, 0, 1);
  touch (&f, 100, 0, 0);
  assert_counts (&f, 1, 0, 0);
  gtk_window_destroy (GTK_WINDOW (f.window));
}

/* The page before is on the side without an action. */
static void
test_pager_gets_it (void)
{
  Fixture f;

  fixture_init (&f, PAGER);
  touch (&f, 80, 240, 0);
  assert_counts (&f, 0, 0, 0);
  g_assert_cmpstr (adw_view_stack_get_visible_child_name (f.stack), ==, "before");
  gtk_window_destroy (GTK_WINDOW (f.window));
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_data_func ("/swipe-bin-tap/list-box", GINT_TO_POINTER (LIST_BOX), test_row);
  g_test_add_data_func ("/swipe-bin-tap/list-view", GINT_TO_POINTER (LIST_VIEW), test_row);
  g_test_add_func ("/swipe-bin-tap/pager-gets-it", test_pager_gets_it);
  return g_test_run ();
}
