/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielSelectionGesture and PrielSelectionCheck on both lists (docs/design/selection-mode.md):
 * the long press that opens the mode, the range a drag selects, the edge scroll, the lift, the
 * haptics at most once per row, leaving, and the checks. The touch itself is the gesture's seam;
 * the arbitration with the context bin and the swipe bin is in the injected-touch tests. */

#include <adwaita.h>
#include <priel.h>

#include "priel-selection-check-private.h"
#include "priel-selection-gesture-private.h"
#include "priel-test-log.h"

#define N_ROWS 40

typedef struct
{
  GtkWidget             *window;
  GtkWidget             *scroll;
  GtkWidget             *list;
  PrielSelectionGesture *gesture;
  gboolean               view;
  GtkWidget             *rows[N_ROWS];
  guint                  activations;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
on_activate (gpointer a G_GNUC_UNUSED, gpointer b G_GNUC_UNUSED, Fixture *f)
{
  f->activations++;
}

static void
setup_item (GtkListItemFactory *factory G_GNUC_UNUSED, GtkListItem *item, gpointer data G_GNUC_UNUSED)
{
  GtkWidget *grid = gtk_grid_new ();
  GtkWidget *label = gtk_label_new ("");

  gtk_widget_set_hexpand (label, TRUE);
  gtk_grid_attach (GTK_GRID (grid), priel_selection_check_new (), 0, 0, 1, 1);
  gtk_grid_attach (GTK_GRID (grid), label, 1, 0, 1, 1);
  gtk_widget_set_size_request (grid, -1, 48);
  gtk_list_item_set_child (item, grid);
}

static void
bind_item (GtkListItemFactory *factory G_GNUC_UNUSED, GtkListItem *item, gpointer data G_GNUC_UNUSED)
{
  GtkWidget *label = gtk_widget_get_last_child (gtk_list_item_get_child (item));

  gtk_label_set_text (GTK_LABEL (label), gtk_string_object_get_string (gtk_list_item_get_item (item)));
}

static GtkWidget *
row_of (Fixture *f, guint i)
{
  if (f->view) {
    for (GtkWidget *c = gtk_widget_get_first_child (f->list); c; c = gtk_widget_get_next_sibling (c)) {
      GtkWidget *label = gtk_widget_get_last_child (gtk_widget_get_first_child (c));
      char       want[16];

      g_snprintf (want, sizeof want, "Row %u", i);
      if (GTK_IS_LABEL (label) && g_str_equal (gtk_label_get_text (GTK_LABEL (label)), want))
        return c;
    }
    return NULL;
  }
  return f->rows[i];
}

static void
fixture_init (Fixture *f, gboolean view)
{
  memset (f, 0, sizeof *f);
  f->view = view;
  f->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (f->window), 360, 320);
  f->scroll = priel_scroll_view_new ();
  if (view) {
    GtkStringList      *strings = gtk_string_list_new (NULL);
    GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();

    for (guint i = 0; i < N_ROWS; i++) {
      char *s = g_strdup_printf ("Row %u", i);

      gtk_string_list_append (strings, s);
      g_free (s);
    }
    g_signal_connect (factory, "setup", G_CALLBACK (setup_item), NULL);
    g_signal_connect (factory, "bind", G_CALLBACK (bind_item), NULL);
    f->list = gtk_list_view_new (GTK_SELECTION_MODEL (gtk_multi_selection_new (G_LIST_MODEL (strings))), factory);
    g_signal_connect (f->list, "activate", G_CALLBACK (on_activate), f);
  } else {
    f->list = gtk_list_box_new ();
    gtk_list_box_set_selection_mode (GTK_LIST_BOX (f->list), GTK_SELECTION_NONE);
    g_signal_connect (f->list, "row-activated", G_CALLBACK (on_activate), f);
    for (guint i = 0; i < N_ROWS; i++) {
      GtkWidget *grid = gtk_grid_new ();
      char      *s = g_strdup_printf ("Row %u", i);

      gtk_grid_attach (GTK_GRID (grid), priel_selection_check_new (), 0, 0, 1, 1);
      gtk_grid_attach (GTK_GRID (grid), gtk_label_new (s), 1, 0, 1, 1);
      gtk_widget_set_size_request (grid, -1, 48);
      g_free (s);
      gtk_list_box_append (GTK_LIST_BOX (f->list), grid);
      f->rows[i] = gtk_widget_get_parent (grid);
    }
  }
  priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (f->scroll), f->list);
  f->gesture = priel_selection_gesture_new ();
  priel_selection_gesture_set_list (f->gesture, f->list);
  gtk_window_set_child (GTK_WINDOW (f->window), f->scroll);
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (f->list) && row_of (f, 3)); i++)
    spin (10);
  spin (200);
}

static void
fixture_done (Fixture *f)
{
  g_object_unref (f->gesture);
  gtk_window_destroy (GTK_WINDOW (f->window));
  spin (50);
}

static gboolean
selected (Fixture *f, guint i)
{
  GtkWidget *r = row_of (f, i);

  return r && (gtk_widget_get_state_flags (r) & GTK_STATE_FLAG_SELECTED);
}

static void
test_long_press_enters (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));
  g_assert_false (priel_selection_gesture_get_active (f.gesture));
  priel_selection_gesture_press_row (f.gesture, row_of (&f, 2), 1000);
  g_assert_true (priel_selection_gesture_get_active (f.gesture));
  g_assert_cmpuint (priel_selection_gesture_get_n_selected (f.gesture), ==, 1);
  g_assert_true (selected (&f, 2));
  g_assert_cmpuint (priel_selection_gesture_get_haptic_count (f.gesture, EBB_HAPTIC_LONG_PRESS), ==, 1);
  priel_selection_gesture_lift (f.gesture);
  g_assert_cmpuint (f.activations, ==, 0);
  g_assert_true (priel_selection_gesture_get_active (f.gesture));
  fixture_done (&f);
}

static void
test_drag_range_haptic_gap (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));
  priel_selection_gesture_press_row (f.gesture, row_of (&f, 1), 1000);
  priel_selection_gesture_move_to_row (f.gesture, row_of (&f, 3), 1050);
  g_assert_true (selected (&f, 1) && selected (&f, 2) && selected (&f, 3));
  g_assert_cmpuint (priel_selection_gesture_get_n_selected (f.gesture), ==, 3);
  /* Inside the 100 ms of the long press: silent. */
  g_assert_cmpuint (priel_selection_gesture_get_haptic_count (f.gesture, EBB_HAPTIC_SELECTION), ==, 0);
  priel_selection_gesture_move_to_row (f.gesture, row_of (&f, 4), 1200);
  g_assert_cmpuint (priel_selection_gesture_get_haptic_count (f.gesture, EBB_HAPTIC_SELECTION), ==, 1);
  /* Dragging back unselects what the finger leaves. */
  priel_selection_gesture_move_to_row (f.gesture, row_of (&f, 2), 1210);
  g_assert_false (selected (&f, 3));
  g_assert_cmpuint (priel_selection_gesture_get_haptic_count (f.gesture, EBB_HAPTIC_SELECTION), ==, 1);
  priel_selection_gesture_lift (f.gesture);
  g_assert_cmpuint (f.activations, ==, 0);
  fixture_done (&f);
}

static void
test_edge_scroll (gconstpointer data)
{
  Fixture        f;
  GtkAdjustment *adj;
  double         h;

  fixture_init (&f, GPOINTER_TO_INT (data));
  adj = priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (f.scroll));
  h = gtk_widget_get_height (f.scroll);
  priel_selection_gesture_press_row (f.gesture, row_of (&f, 1), 1000);
  /* Past the drag threshold, into the lower strip: the list scrolls and the range grows. */
  priel_selection_gesture_move_to_y (f.gesture, h - 5, 1100);
  priel_selection_gesture_frame (f.gesture, 1116);
  g_assert_cmpfloat (gtk_adjustment_get_value (adj), >, 0);
  g_assert_cmpfloat (priel_selection_gesture_get_last_step (f.gesture), >, 0);
  g_assert_true (priel_selection_gesture_get_ticking (f.gesture));
  priel_selection_gesture_lift (f.gesture);
  g_assert_false (priel_selection_gesture_get_ticking (f.gesture));
  g_assert_false (priel_selection_gesture_get_owned (f.gesture));
  fixture_done (&f);
}

static void
test_leave (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data));
  priel_selection_gesture_press_row (f.gesture, row_of (&f, 1), 1000);
  priel_selection_gesture_lift (f.gesture);
  priel_selection_gesture_set_active (f.gesture, FALSE);
  g_assert_false (priel_selection_gesture_get_active (f.gesture));
  g_assert_cmpuint (priel_selection_gesture_get_n_selected (f.gesture), ==, 0);
  g_assert_false (selected (&f, 1));
  /* The Select button: enter with the selection as it is, nothing selected. */
  priel_selection_gesture_set_active (f.gesture, TRUE);
  g_assert_true (priel_selection_gesture_get_active (f.gesture));
  g_assert_cmpuint (priel_selection_gesture_get_n_selected (f.gesture), ==, 0);
  fixture_done (&f);
}

static void
test_check_follows (gconstpointer data)
{
  Fixture              f;
  GtkWidget           *check;
  PrielSelectionCheck *c;

  fixture_init (&f, GPOINTER_TO_INT (data));
  check = gtk_widget_get_first_child (gtk_widget_get_first_child (row_of (&f, 2)));
  g_assert_true (PRIEL_IS_SELECTION_CHECK (check));
  c = PRIEL_SELECTION_CHECK (check);
  g_assert_true (gtk_widget_has_css_class (row_of (&f, 2), "has-selection-check"));
  g_assert_false (gtk_revealer_get_reveal_child (GTK_REVEALER (priel_selection_check_get_revealer (c))));
  priel_selection_gesture_press_row (f.gesture, row_of (&f, 2), 1000);
  priel_selection_gesture_lift (f.gesture);
  g_assert_true (gtk_revealer_get_reveal_child (GTK_REVEALER (priel_selection_check_get_revealer (c))));
  g_assert_true (gtk_check_button_get_active (GTK_CHECK_BUTTON (priel_selection_check_get_button (c))));
  priel_selection_gesture_set_active (f.gesture, FALSE);
  g_assert_false (gtk_revealer_get_reveal_child (GTK_REVEALER (priel_selection_check_get_revealer (c))));
  g_assert_false (gtk_check_button_get_active (GTK_CHECK_BUTTON (priel_selection_check_get_button (c))));
  fixture_done (&f);
}

/* Every visible CSS node under a list row is walked on each state change of any row before it
 * (GTK marks all following siblings invalid), so a check that shows nothing at rest must not keep
 * its button and the button's check node visible. */
static guint
visible_nodes (GtkWidget *w)
{
  guint n = 1;

  if (!gtk_widget_get_visible (w))
    return 0;
  for (GtkWidget *c = gtk_widget_get_first_child (w); c; c = gtk_widget_get_next_sibling (c))
    n += visible_nodes (c);

  return n;
}

static int
natural_height (GtkWidget *w)
{
  int nat;

  gtk_widget_measure (w, GTK_ORIENTATION_VERTICAL, -1, NULL, &nat, NULL, NULL);

  return nat;
}

static void
test_resting_check_is_cheap (gconstpointer data)
{
  Fixture    f;
  GtkWidget *check;
  int        resting;

  fixture_init (&f, GPOINTER_TO_INT (data));
  check = gtk_widget_get_first_child (gtk_widget_get_first_child (row_of (&f, 2)));
  g_assert_true (PRIEL_IS_SELECTION_CHECK (check));
  g_assert_cmpuint (visible_nodes (check), <=, 2);
  resting = natural_height (check);
  priel_selection_gesture_set_active (f.gesture, TRUE);
  spin (400);
  g_assert_cmpuint (visible_nodes (check), ==, 4);
  g_assert_cmpint (natural_height (check), ==, resting);
  priel_selection_gesture_set_active (f.gesture, FALSE);
  spin (400);
  g_assert_cmpuint (visible_nodes (check), <=, 2);
  g_assert_cmpint (natural_height (check), ==, resting);
  g_assert_cmpint (resting, >=, 34);
  g_object_set (gtk_settings_get_default (), "gtk-interface-contrast", GTK_INTERFACE_CONTRAST_MORE, NULL);
  spin (100);
  g_assert_cmpint (natural_height (check), ==, resting);
  g_object_set (gtk_settings_get_default (), "gtk-interface-contrast", GTK_INTERFACE_CONTRAST_NO_PREFERENCE, NULL);
  fixture_done (&f);
}

static void
test_one_gesture_per_list (void)
{
  Fixture                f;
  PrielSelectionGesture *other = priel_selection_gesture_new ();

  fixture_init (&f, FALSE);
  g_test_expect_message ("Priel", G_LOG_LEVEL_WARNING, "*already has a gesture*");
  priel_selection_gesture_set_list (other, f.list);
  g_test_assert_expected_messages ();
  g_assert_null (priel_selection_gesture_get_list (other));
  g_object_unref (other);
  fixture_done (&f);
}

/* The list holds the gesture, and the app's model lives on when the list goes: nothing may reach
 * the gesture through it any more. */
static void
test_model_outlives_list (void)
{
  Fixture            f;
  GtkSelectionModel *model;
  gpointer           gone;

  fixture_init (&f, TRUE);
  model = g_object_ref (gtk_list_view_get_model (GTK_LIST_VIEW (f.list)));
  gone = f.gesture;
  g_object_add_weak_pointer (G_OBJECT (f.gesture), &gone);
  g_object_unref (f.gesture);
  g_assert_nonnull (gone);
  gtk_window_destroy (GTK_WINDOW (f.window));
  spin (50);
  g_assert_null (gone);
  g_assert_cmpuint (g_signal_handlers_disconnect_matched (model, G_SIGNAL_MATCH_DATA, 0, 0, NULL, NULL, f.gesture), ==, 0);
  gtk_selection_model_select_item (model, 1, TRUE);
  g_object_unref (model);
}

/* The app keeps no reference of its own ("The lifetime"): taking the gesture off its list frees it. */
static void
test_detach_frees (gconstpointer data)
{
  Fixture  f;
  gpointer gone;

  fixture_init (&f, GPOINTER_TO_INT (data));
  gone = f.gesture;
  g_object_add_weak_pointer (G_OBJECT (f.gesture), &gone);
  g_object_unref (f.gesture);
  priel_selection_gesture_set_list (f.gesture, NULL);
  g_assert_null (gone);
  gtk_window_destroy (GTK_WINDOW (f.window));
  spin (50);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  for (int v = 0; v < 2; v++) {
    const char *k = v ? "view" : "box";
    char       *p;

    p = g_strdup_printf ("/selection-mode/%s/long-press-enters", k);
    g_test_add_data_func (p, GINT_TO_POINTER (v), (GTestDataFunc) test_long_press_enters);
    g_free (p);
    p = g_strdup_printf ("/selection-mode/%s/drag-range-haptic-gap", k);
    g_test_add_data_func (p, GINT_TO_POINTER (v), (GTestDataFunc) test_drag_range_haptic_gap);
    g_free (p);
    p = g_strdup_printf ("/selection-mode/%s/edge-scroll", k);
    g_test_add_data_func (p, GINT_TO_POINTER (v), (GTestDataFunc) test_edge_scroll);
    g_free (p);
    p = g_strdup_printf ("/selection-mode/%s/leave", k);
    g_test_add_data_func (p, GINT_TO_POINTER (v), (GTestDataFunc) test_leave);
    g_free (p);
    p = g_strdup_printf ("/selection-mode/%s/check-follows", k);
    g_test_add_data_func (p, GINT_TO_POINTER (v), (GTestDataFunc) test_check_follows);
    g_free (p);
    p = g_strdup_printf ("/selection-mode/%s/resting-check-is-cheap", k);
    g_test_add_data_func (p, GINT_TO_POINTER (v), (GTestDataFunc) test_resting_check_is_cheap);
    g_free (p);
  }
  g_test_add_func ("/selection-mode/model-outlives-list", test_model_outlives_list);
  g_test_add_data_func ("/selection-mode/detach-frees/box", GINT_TO_POINTER (0), test_detach_frees);
  g_test_add_data_func ("/selection-mode/detach-frees/view", GINT_TO_POINTER (1), test_detach_frees);
  g_test_add_func ("/selection-mode/one-gesture-per-list", test_one_gesture_per_list);
  return g_test_run ();
}
