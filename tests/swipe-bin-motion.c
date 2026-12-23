/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The motion table of docs/design/swipe-bin.md (M1 to M16) driven through the test seam of
 * src/priel-swipe-bin-private.h. The rows that need a second finger (M10, M11, M14 by touch) are
 * in tests/swipe-bin.c's injected traces. */

#include <adwaita.h>
#include <math.h>
#include <priel.h>

#include "ebb-haptics.h"
#include "ebb-swipe-tracker-private.h"
#include "priel-swipe-bin-private.h"
#include "priel-test-log.h"

typedef struct
{
  GtkWidget        *window;
  PrielSwipeBin    *bin;
  PrielSwipeAction *start;
  PrielSwipeAction *end;
  guint             started;
  guint             ended;
} Fixture;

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
settle (Fixture *f)
{
  for (int i = 0; i < 400 && priel_swipe_bin_get_phase (f->bin) != PRIEL_SWIPE_PHASE_REST; i++)
    spin (10);
  spin (50);
}

static void
on_start (GSimpleAction *a G_GNUC_UNUSED, GVariant *p G_GNUC_UNUSED, gpointer data)
{
  ((Fixture *) data)->started++;
}

static void
on_end (GSimpleAction *a G_GNUC_UNUSED, GVariant *p G_GNUC_UNUSED, gpointer data)
{
  ((Fixture *) data)->ended++;
}

static void
fixture_init (Fixture *f)
{
  GSimpleActionGroup *group = g_simple_action_group_new ();
  GSimpleAction      *sa = g_simple_action_new ("start", NULL);
  GSimpleAction      *ea = g_simple_action_new ("end", NULL);
  GtkWidget          *content = gtk_label_new ("Row");
  GtkWidget          *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  memset (f, 0, sizeof *f);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE,
                "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  g_signal_connect (sa, "activate", G_CALLBACK (on_start), f);
  g_signal_connect (ea, "activate", G_CALLBACK (on_end), f);
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (sa));
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (ea));
  g_object_unref (sa);
  g_object_unref (ea);

  gtk_widget_set_size_request (content, -1, 75);
  f->start = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Mark as Read", "icon-name", "mail-read-symbolic",
                           "action-name", "test.start", NULL);
  f->end = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Delete", "icon-name", "user-trash-symbolic",
                         "action-name", "test.end", "role", PRIEL_SWIPE_ROLE_DESTRUCTIVE, "dismisses", TRUE, NULL);
  f->bin = PRIEL_SWIPE_BIN (g_object_new (PRIEL_TYPE_SWIPE_BIN, "child", content,
                                          "start-action", f->start, "end-action", f->end, NULL));
  gtk_widget_set_valign (GTK_WIDGET (f->bin), GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (f->bin));

  f->window = gtk_window_new ();
  gtk_widget_insert_action_group (f->window, "test", G_ACTION_GROUP (group));
  g_object_unref (group);
  gtk_window_set_default_size (GTK_WINDOW (f->window), 360, 300);
  gtk_window_set_child (GTK_WINDOW (f->window), box);
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (f->bin)) && gtk_widget_get_width (GTK_WIDGET (f->bin)) > 0); i++)
    spin (10);
  spin (200);
}

static void
fixture_done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
}

static void
test_m1_m2_m3_follows (void)
{
  Fixture f;

  fixture_init (&f);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 20, FALSE, 0);
  g_assert_cmpint (priel_swipe_bin_get_offset (f.bin), ==, 20);
  g_assert_false (priel_swipe_bin_get_armed (f.bin));

  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 180, FALSE, 0);
  g_assert_cmpint (priel_swipe_bin_get_offset (f.bin), ==, 180);
  g_assert_true (priel_swipe_bin_get_armed (f.bin));
  g_assert_cmpuint (priel_swipe_bin_get_haptic_count (f.bin, EBB_HAPTIC_ARMED), ==, 1);

  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 20, FALSE, 0);
  g_assert_false (priel_swipe_bin_get_armed (f.bin));
  priel_swipe_bin_cancel (f.bin);
  settle (&f);
  fixture_done (&f);
}

/* M10: a second touch that claims a settling spring takes the row where it was last drawn. The
 * claim lands between frames at 1 ms steps, so any restart from the target, the start or a
 * swallowed threshold shows as more than a pixel. The spring itself moving before the claim is
 * intended. */
static void
test_m10_catch_keeps_position (void)
{
  Fixture f;
  int     delays[] = { 5, 17, 29, 41, 63 };

  fixture_init (&f);
  for (guint i = 0; i < G_N_ELEMENTS (delays); i++) {
    EbbSwipeTracker *tracker = priel_swipe_bin_get_tracker (f.bin);
    double          *jump;
    int              before, after;

    priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 120, FALSE, 0);
    /* A held offset is drawn by the next frame; claim against the row the eye has seen. */
    spin (100);
    priel_swipe_bin_release (f.bin, -100);
    g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_CANCEL);
    spin (delays[i]);
    before = priel_swipe_bin_get_offset (f.bin);
    g_assert_cmpint (before, >, 0);

    priel_swipe_bin_prepare_touch (f.bin);
    ebb_swipe_tracker_feed_begin (tracker, EBB_DEVICE_TOUCHSCREEN, 0);
    ebb_swipe_tracker_feed_update (tracker, 40, 0, 10);
    ebb_swipe_tracker_feed_update (tracker, 60, 0, 20);
    g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_DRAG);

    jump = g_object_steal_data (G_OBJECT (f.bin), "priel-claim-jump");
    g_assert_nonnull (jump);
    g_assert_cmpfloat (*jump, <=, 1);
    g_free (jump);
    after = priel_swipe_bin_get_offset (f.bin);
    /* No claim threshold swallowed: the finger's 20 px after the claim are all in the offset. */
    g_assert_cmpint (abs (after - before), <=, 21);
    g_assert_cmpint (abs (after - before), >=, 19 - 4);

    ebb_swipe_tracker_feed_cancel (tracker);
    settle (&f);
  }
  fixture_done (&f);
}

static void
check_spring (Fixture *f, double to, double velocity_px)
{
  PrielSwipeMotion m;

  priel_swipe_bin_get_motion (f->bin, &m);
  g_assert_false (m.timed);
  g_assert_cmpfloat_with_epsilon (m.damping, 1, 1e-6);
  g_assert_cmpfloat_with_epsilon (m.mass, 1, 1e-6);
  g_assert_cmpfloat_with_epsilon (m.stiffness, 1000, 1e-6);
  g_assert_true (m.clamp);
  g_assert_cmpfloat_with_epsilon (m.value_to, to, 1e-6);
  g_assert_cmpfloat_with_epsilon (m.initial_velocity, velocity_px / 360.0, 1e-3);
}

static void
test_m4_cancel (void)
{
  Fixture f;

  fixture_init (&f);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 20, FALSE, 0);
  priel_swipe_bin_release (f.bin, -300);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_CANCEL);
  check_spring (&f, 0, -300);
  g_assert_false (priel_swipe_bin_get_armed (f.bin));
  settle (&f);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpint (priel_swipe_bin_get_offset (f.bin), ==, 0);
  g_assert_null (priel_swipe_bin_get_strip (f.bin));
  g_assert_cmpuint (f.started, ==, 0);
  g_assert_cmpuint (priel_swipe_bin_get_haptic_count (f.bin, EBB_HAPTIC_COMMIT), ==, 0);
  fixture_done (&f);
}

/* requires-distance: speed towards the open side counts for nothing before the arm distance and does
 * not get in the way after it. A flick back cancels as ever. */
static void
test_requires_distance (void)
{
  static const struct
  {
    int      offset;
    double   velocity;
    gboolean commits;
  } cases[] = { { 125, 3000, FALSE }, { 126, 3000, TRUE }, { 126, 0, TRUE }, { 200, -300, FALSE } };
  Fixture f;
  guint   started = 0;

  fixture_init (&f);
  g_assert_false (priel_swipe_action_get_requires_distance (f.start));
  g_object_set (f.start, "requires-distance", TRUE, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (cases); i++) {
    priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, cases[i].offset, FALSE, 0);
    priel_swipe_bin_release (f.bin, cases[i].velocity);
    g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==,
                     cases[i].commits ? PRIEL_SWIPE_PHASE_COMMIT_BACK : PRIEL_SWIPE_PHASE_CANCEL);
    g_assert_cmpint (priel_swipe_bin_get_armed (f.bin), ==, cases[i].commits);
    settle (&f);
    started += cases[i].commits;
    g_assert_cmpuint (f.started, ==, started);
  }
  fixture_done (&f);
}

static void
test_m5_m6_commit_back (void)
{
  Fixture                           f;
  GtkAccessibleAnnouncementPriority priority = 0;

  fixture_init (&f);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 100, FALSE, 0);
  priel_swipe_bin_release (f.bin, 1667);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_COMMIT_BACK);
  g_assert_true (priel_swipe_bin_get_armed (f.bin));
  g_assert_cmpuint (priel_swipe_bin_get_haptic_count (f.bin, EBB_HAPTIC_COMMIT), ==, 1);
  g_assert_cmpuint (priel_swipe_bin_get_haptic_count (f.bin, EBB_HAPTIC_ARMED), ==, 0);
  check_spring (&f, 0, 1667);
  g_assert_cmpuint (f.started, ==, 0);
  settle (&f);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpuint (f.started, ==, 1);
  g_assert_cmpuint (priel_swipe_bin_get_announcement_count (f.bin), ==, 1);
  g_assert_cmpstr (priel_swipe_bin_get_announcement (f.bin, &priority), ==, "Mark as Read");
  g_assert_cmpint (priority, ==, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
  fixture_done (&f);
}

static void
test_m7_m8_m9_dismiss (void)
{
  Fixture          f;
  PrielSwipeMotion m;

  fixture_init (&f);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_END, 250, FALSE, 0);
  priel_swipe_bin_release (f.bin, 800);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_EXIT);
  check_spring (&f, 1, 800);
  g_assert_cmpuint (priel_swipe_bin_get_haptic_count (f.bin, EBB_HAPTIC_COMMIT), ==, 1);
  g_assert_cmpuint (f.ended, ==, 0);
  settle (&f);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  priel_swipe_bin_get_motion (f.bin, &m);
  g_assert_true (m.timed);
  g_assert_cmpuint (m.duration, ==, 200);
  g_assert_cmpfloat_with_epsilon (m.value_to, 1, 1e-6);
  g_assert_cmpuint (f.ended, ==, 1);
  g_assert_cmpuint (priel_swipe_bin_get_announcement_count (f.bin), ==, 1);
  g_assert_cmpint (gtk_widget_get_height (GTK_WIDGET (f.bin)), ==, 75);
  g_assert_null (priel_swipe_bin_get_strip (f.bin));
  fixture_done (&f);
}

static void
test_m8_height (void)
{
  Fixture f;

  fixture_init (&f);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_END, 0, TRUE, 0.5);
  spin (100);
  g_assert_cmpint (gtk_widget_get_height (GTK_WIDGET (f.bin)), ==, 38);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_END, 0, TRUE, 0.4);
  spin (100);
  g_assert_cmpint (gtk_widget_get_height (GTK_WIDGET (f.bin)), ==, 45);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_NONE, 0, FALSE, 0);
  spin (100);
  g_assert_cmpint (gtk_widget_get_height (GTK_WIDGET (f.bin)), ==, 75);
  fixture_done (&f);
}

static void
test_m12_cancel (void)
{
  Fixture f;

  fixture_init (&f);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 250, FALSE, 0);
  priel_swipe_bin_cancel (f.bin);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_CANCEL);
  check_spring (&f, 0, 0);
  settle (&f);
  g_assert_cmpuint (f.started, ==, 0);
  g_assert_cmpuint (priel_swipe_bin_get_announcement_count (f.bin), ==, 0);
  g_assert_cmpuint (priel_swipe_bin_get_haptic_count (f.bin, EBB_HAPTIC_COMMIT), ==, 0);

  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_END, 100, FALSE, 0);
  g_object_set (f.bin, "end-action", NULL, NULL);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_CANCEL);
  settle (&f);
  g_assert_cmpuint (f.ended, ==, 0);
  fixture_done (&f);
}

static void
test_m13_unmap (void)
{
  Fixture f;

  fixture_init (&f);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_END, 250, FALSE, 0);
  priel_swipe_bin_release (f.bin, 0);
  g_assert_cmpuint (f.ended, ==, 0);
  gtk_widget_set_visible (f.window, FALSE);
  spin (100);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpuint (f.ended, ==, 1);
  fixture_done (&f);
}

/* A long list hands a row to another item when it jumps far, as it does from an index strip, and the
 * factory then sets that item's target. A jump during the exit must not redirect the commit. */
static void
on_delete (GSimpleAction *a G_GNUC_UNUSED, GVariant *target, gpointer data)
{
  g_string_append_printf (data, "%s;", g_variant_get_string (target, NULL));
}

static void
list_setup_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED, GtkListItem *item, gpointer data G_GNUC_UNUSED)
{
  PrielSwipeAction *action = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Delete", "action-name", "list.delete",
                                           "dismisses", TRUE, NULL);
  GtkWidget        *label = gtk_label_new (NULL);

  gtk_widget_set_size_request (label, -1, 60);
  gtk_list_item_set_child (item, g_object_new (PRIEL_TYPE_SWIPE_BIN, "child", label, "end-action", action, NULL));
  g_object_unref (action);
}

static void
list_bind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED, GtkListItem *item, gpointer data G_GNUC_UNUSED)
{
  PrielSwipeBin *bin = PRIEL_SWIPE_BIN (gtk_list_item_get_child (item));
  const char    *id = gtk_string_object_get_string (gtk_list_item_get_item (item));

  gtk_label_set_text (GTK_LABEL (priel_swipe_bin_get_child (bin)), id);
  priel_swipe_action_set_action_target (priel_swipe_bin_get_end_action (bin), "s", id);
}

static PrielSwipeBin *
find_bin (GtkWidget *widget, const char *id)
{
  if (PRIEL_IS_SWIPE_BIN (widget)) {
    GVariant *target = priel_swipe_action_get_action_target_value (priel_swipe_bin_get_end_action (PRIEL_SWIPE_BIN (widget)));

    return target && g_str_equal (g_variant_get_string (target, NULL), id) ? PRIEL_SWIPE_BIN (widget) : NULL;
  }
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    PrielSwipeBin *found = find_bin (child, id);

    if (found)
      return found;
  }
  return NULL;
}

static void
test_commit_survives_a_rebind (void)
{
  GtkStringList      *model = gtk_string_list_new (NULL);
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  GSimpleActionGroup *group = g_simple_action_group_new ();
  GSimpleAction      *remove = g_simple_action_new ("delete", G_VARIANT_TYPE_STRING);
  GString            *deleted = g_string_new (NULL);
  GtkWidget          *window = gtk_window_new ();
  GtkWidget          *scroller = gtk_scrolled_window_new ();
  GtkWidget          *view;
  PrielSwipeBin      *bin = NULL;
  PrielSwipeMotion    motion;

  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE,
                "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  g_signal_connect (factory, "setup", G_CALLBACK (list_setup_cb), NULL);
  g_signal_connect (factory, "bind", G_CALLBACK (list_bind_cb), NULL);
  g_signal_connect (remove, "activate", G_CALLBACK (on_delete), deleted);
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (remove));
  gtk_widget_insert_action_group (window, "list", G_ACTION_GROUP (group));
  for (int i = 0; i < 1000; i++)
    gtk_string_list_take (model, g_strdup_printf ("%d", i));
  view = gtk_list_view_new (GTK_SELECTION_MODEL (gtk_no_selection_new (G_LIST_MODEL (g_object_ref (model)))), factory);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), view);
  gtk_window_set_default_size (GTK_WINDOW (window), 360, 300);
  gtk_window_set_child (GTK_WINDOW (window), scroller);
  gtk_window_present (GTK_WINDOW (window));
  for (int i = 0; i < 200 && !((bin = find_bin (scroller, "1")) && gtk_widget_get_width (GTK_WIDGET (bin)) > 0); i++)
    spin (10);
  spin (200);

  g_assert_nonnull (bin);
  priel_swipe_bin_hold (bin, PRIEL_SWIPE_SIDE_END, 250, FALSE, 0);
  priel_swipe_bin_release (bin, 0);
  g_assert_cmpint (priel_swipe_bin_get_phase (bin), ==, PRIEL_SWIPE_PHASE_EXIT);
  g_object_add_weak_pointer (G_OBJECT (bin), (gpointer *) &bin);
  gtk_list_view_scroll_to (GTK_LIST_VIEW (view), 900, GTK_LIST_SCROLL_NONE, NULL);
  /* The case itself: the row runs on, for another item now. */
  g_assert_nonnull (bin);
  priel_swipe_bin_get_motion (bin, &motion);
  g_assert_true (motion.running);
  g_assert_null (find_bin (scroller, "1"));

  for (int i = 0; i < 400 && priel_swipe_bin_get_phase (bin) != PRIEL_SWIPE_PHASE_REST; i++)
    spin (10);
  g_assert_cmpstr (deleted->str, ==, "1;");
  g_object_remove_weak_pointer (G_OBJECT (bin), (gpointer *) &bin);

  gtk_window_destroy (GTK_WINDOW (window));
  g_string_free (deleted, TRUE);
  g_object_unref (remove);
  g_object_unref (group);
  g_object_unref (model);
}

static void
test_m14_openable (void)
{
  Fixture f;

  fixture_init (&f);
  g_assert_true (priel_swipe_bin_get_openable (f.bin, PRIEL_SWIPE_SIDE_START));
  g_assert_true (priel_swipe_bin_get_openable (f.bin, PRIEL_SWIPE_SIDE_END));
  g_object_set (f.bin, "end-action", NULL, NULL);
  g_assert_false (priel_swipe_bin_get_openable (f.bin, PRIEL_SWIPE_SIDE_END));
  g_assert_true (priel_swipe_bin_get_openable (f.bin, PRIEL_SWIPE_SIDE_START));
  fixture_done (&f);
}

static void
test_m15_no_gesture (void)
{
  Fixture f;

  fixture_init (&f);
  gtk_widget_activate_action (GTK_WIDGET (f.bin), "swipe.start", NULL);
  spin (50);
  g_assert_cmpuint (f.started, ==, 1);
  g_assert_cmpuint (priel_swipe_bin_get_announcement_count (f.bin), ==, 0);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  fixture_done (&f);
}

static void
test_off_jumps (void)
{
  Fixture f;

  fixture_init (&f);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", FALSE, NULL);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 250, FALSE, 0);
  priel_swipe_bin_release (f.bin, 0);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpuint (f.started, ==, 1);

  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_END, 250, FALSE, 0);
  priel_swipe_bin_release (f.bin, 0);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpuint (f.ended, ==, 1);

  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_START, 20, FALSE, 0);
  priel_swipe_bin_release (f.bin, 0);
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_REST);
  g_assert_cmpint (priel_swipe_bin_get_offset (f.bin), ==, 0);
  fixture_done (&f);
}

static void
test_reduced (void)
{
  Fixture          f;
  PrielSwipeMotion m;

  fixture_init (&f);
  g_object_set (gtk_settings_get_default (), "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_REDUCE, NULL);
  priel_swipe_bin_hold (f.bin, PRIEL_SWIPE_SIDE_END, 250, FALSE, 0);
  priel_swipe_bin_release (f.bin, 500);
  /* the spring that continues a finger stays */
  g_assert_cmpint (priel_swipe_bin_get_phase (f.bin), ==, PRIEL_SWIPE_PHASE_EXIT);
  check_spring (&f, 1, 500);
  settle (&f);
  /* the collapse jumps */
  priel_swipe_bin_get_motion (f.bin, &m);
  g_assert_true (m.timed);
  g_assert_cmpuint (f.ended, ==, 1);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/swipe-bin-motion/m1-m3-follows", test_m1_m2_m3_follows);
  g_test_add_func ("/swipe-bin-motion/m4-cancel", test_m4_cancel);
  g_test_add_func ("/swipe-bin-motion/m10-catch-keeps-position", test_m10_catch_keeps_position);
  g_test_add_func ("/swipe-bin-motion/requires-distance", test_requires_distance);
  g_test_add_func ("/swipe-bin-motion/m5-m6-commit-back", test_m5_m6_commit_back);
  g_test_add_func ("/swipe-bin-motion/m7-m9-dismiss", test_m7_m8_m9_dismiss);
  g_test_add_func ("/swipe-bin-motion/m8-height", test_m8_height);
  g_test_add_func ("/swipe-bin-motion/m12-cancel", test_m12_cancel);
  g_test_add_func ("/swipe-bin-motion/m13-unmap", test_m13_unmap);
  g_test_add_func ("/swipe-bin-motion/commit-survives-a-rebind", test_commit_survives_a_rebind);
  g_test_add_func ("/swipe-bin-motion/m14-openable", test_m14_openable);
  g_test_add_func ("/swipe-bin-motion/m15-no-gesture", test_m15_no_gesture);
  g_test_add_func ("/swipe-bin-motion/animations-off-jump", test_off_jumps);
  g_test_add_func ("/swipe-bin-motion/reduced-motion", test_reduced);
  return g_test_run ();
}
