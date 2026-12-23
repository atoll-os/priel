/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielMediaViewer and assistive technology (docs/design/media-viewer.md, "Accessibility"): the
 * role and the modal property, the focus trap and its return, the counter as the description with
 * the chrome hidden, the announcements and their absences, the enabled state of the eight
 * actions, and the buttons' 34 px at doubled text scale. */

#include <adwaita.h>
#include <priel.h>

#include "priel-announce-private.h"
#include "priel-media-viewer-private.h"
#include "priel-test-log.h"

#define ITEMS 5

typedef struct
{
  GtkWidget        *window;
  GtkWidget        *before;
  PrielMediaViewer *viewer;
  GListStore       *store;
} Fixture;

static struct
{
  guint                             count;
  char                             *message;
  GtkAccessibleAnnouncementPriority priority;
  GtkAccessible                    *accessible;
} announced;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
on_announce (GtkAccessible *accessible, const char *message, GtkAccessibleAnnouncementPriority priority, gpointer data G_GNUC_UNUSED)
{
  announced.count++;
  g_free (announced.message);
  announced.message = g_strdup (message);
  announced.priority = priority;
  announced.accessible = accessible;
}

static GtkWidget *
create_item (gpointer item      G_GNUC_UNUSED,
             gpointer user_data G_GNUC_UNUSED)
{
  GtkWidget *picture = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  gtk_widget_set_size_request (picture, 360, 240);
  return picture;
}

static void
fixture_init (Fixture *f)
{
  GtkWidget *overlay = gtk_overlay_new ();

  memset (f, 0, sizeof *f);
  g_free (announced.message);
  memset (&announced, 0, sizeof announced);
  priel_announce_set_hook (on_announce, NULL);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE,
                "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  f->store = g_list_store_new (G_TYPE_OBJECT);
  for (int i = 0; i < ITEMS; i++) {
    GObject *o = g_object_new (G_TYPE_OBJECT, NULL);

    g_list_store_append (f->store, o);
    g_object_unref (o);
  }
  f->before = gtk_button_new_with_label ("Before");
  f->viewer = PRIEL_MEDIA_VIEWER (priel_media_viewer_new ());
  priel_media_viewer_bind_model (f->viewer, G_LIST_MODEL (f->store), create_item, NULL, NULL);
  gtk_widget_set_size_request (overlay, 360, 740);
  gtk_overlay_set_child (GTK_OVERLAY (overlay), f->before);
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), GTK_WIDGET (f->viewer));
  f->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (f->window), 400, 780);
  gtk_window_set_child (GTK_WINDOW (f->window), overlay);
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (f->viewer)) &&
                               gtk_widget_get_width (GTK_WIDGET (f->viewer)) > 0);
       i++)
    spin (10);
  spin (200);
}

static void
fixture_done (Fixture *f)
{
  priel_announce_set_hook (NULL, NULL);
  gtk_window_destroy (GTK_WINDOW (f->window));
  g_object_unref (f->store);
}

static void
settle (Fixture *f)
{
  PrielMediaMotion m;

  for (int i = 0; i < 300; i++) {
    priel_media_viewer_get_motion (f->viewer, &m);
    if (!m.running)
      break;
    spin (10);
  }
  spin (100);
}

/* Open at POSITION without a motion, as the seam does. */
static void
open_at (Fixture *f,
         guint    position)
{
  PrielMediaView v = { 0, 0, 0, 1, 1, 1, 0, 0 };

  priel_media_viewer_set_position (f->viewer, position);
  priel_media_viewer_set_view (f->viewer, &v);
  spin (50);
  announced.count = 0;
}

static void
assert_announced (const char *message)
{
  g_assert_cmpuint (announced.count, ==, 1);
  g_assert_cmpstr (announced.message, ==, message);
  g_assert_cmpint (announced.priority, ==, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
  g_assert_nonnull (announced.accessible);
  announced.count = 0;
}

static void
test_role_and_modal (void)
{
  Fixture f;

  fixture_init (&f);
  g_assert_cmpint (gtk_accessible_get_accessible_role (GTK_ACCESSIBLE (f.viewer)), ==, GTK_ACCESSIBLE_ROLE_GROUP);
  g_assert_false (priel_media_viewer_get_modal (f.viewer));
  open_at (&f, 2);
  g_assert_true (priel_media_viewer_get_modal (f.viewer));
  g_assert_true (announced.accessible == NULL);
  priel_media_viewer_close (f.viewer);
  settle (&f);
  g_assert_false (priel_media_viewer_get_modal (f.viewer));
  fixture_done (&f);
}

static void
test_focus_trap_and_return (void)
{
  Fixture    f;
  GtkWidget *focus;

  fixture_init (&f);
  gtk_widget_grab_focus (f.before);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == f.before);
  open_at (&f, 2);
  priel_media_viewer_set_chrome_visible (f.viewer, TRUE);
  spin (250);
  /* Past the last button it comes back round, and never to the button behind. */
  for (int i = 0; i < 12; i++) {
    g_signal_emit_by_name (f.window, "move-focus", GTK_DIR_TAB_FORWARD);
    focus = gtk_window_get_focus (GTK_WINDOW (f.window));
    g_assert_nonnull (focus);
    g_assert_true (focus == GTK_WIDGET (f.viewer) || gtk_widget_is_ancestor (focus, GTK_WIDGET (f.viewer)));
  }
  /* With the chrome hidden there is nothing to reach but the viewer. */
  priel_media_viewer_set_chrome_visible (f.viewer, FALSE);
  spin (250);
  for (int i = 0; i < 3; i++) {
    g_signal_emit_by_name (f.window, "move-focus", GTK_DIR_TAB_BACKWARD);
    g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == GTK_WIDGET (f.viewer));
  }
  priel_media_viewer_close (f.viewer);
  settle (&f);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == f.before);
  fixture_done (&f);
}

static void
test_counter_is_the_description (void)
{
  Fixture f;

  fixture_init (&f);
  open_at (&f, 2);
  priel_media_viewer_set_chrome_visible (f.viewer, FALSE);
  g_assert_cmpstr (priel_media_viewer_get_description (f.viewer), ==, "3 of 5");
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.next", NULL);
  settle (&f);
  priel_media_viewer_set_chrome_visible (f.viewer, FALSE);
  g_assert_cmpstr (priel_media_viewer_get_description (f.viewer), ==, "4 of 5");
  fixture_done (&f);
}

static void
test_paging_announcements (void)
{
  Fixture f;

  fixture_init (&f);
  open_at (&f, 2);
  /* M8 */
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -200, 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  settle (&f);
  assert_announced ("4 of 5");
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.previous", NULL);
  settle (&f);
  assert_announced ("3 of 5");
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.next", NULL);
  settle (&f);
  assert_announced ("4 of 5");
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.first", NULL);
  settle (&f);
  assert_announced ("1 of 5");
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.last", NULL);
  settle (&f);
  assert_announced ("5 of 5");
  /* An action with nothing that way does nothing. */
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.next", NULL);
  settle (&f);
  g_assert_cmpuint (announced.count, ==, 0);
  fixture_done (&f);
}

static void
test_zoom_announcements (void)
{
  Fixture f;

  fixture_init (&f);
  open_at (&f, 2);
  /* M15 */
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-in", NULL);
  settle (&f);
  assert_announced ("Zoom 150 %");
  /* M12 */
  priel_media_viewer_pinch_begin (f.viewer, 180, 370);
  priel_media_viewer_pinch_scale (f.viewer, 1.5, 180, 370);
  g_assert_cmpuint (announced.count, ==, 0);
  priel_media_viewer_pinch_end (f.viewer);
  settle (&f);
  assert_announced ("Zoom 225 %");
  /* M13 */
  priel_media_viewer_pinch_begin (f.viewer, 180, 370);
  priel_media_viewer_pinch_scale (f.viewer, 3, 180, 370);
  priel_media_viewer_pinch_end (f.viewer);
  settle (&f);
  assert_announced ("Zoom 400 %");
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-reset", NULL);
  settle (&f);
  assert_announced ("Zoom 100 %");
  fixture_done (&f);
}

static void
test_nothing_announced (void)
{
  Fixture f;

  fixture_init (&f);
  /* The open */
  priel_media_viewer_set_position (f.viewer, 2);
  priel_media_viewer_open_at (f.viewer, 2);
  settle (&f);
  g_assert_cmpuint (announced.count, ==, 0);
  /* M11 */
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_DISMISS, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 0, 100);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  settle (&f);
  g_assert_cmpuint (announced.count, ==, 0);
  /* M8 gives up: a page turn that returns */
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -40, 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  settle (&f);
  g_assert_cmpuint (announced.count, ==, 0);
  /* M17 */
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -250, 0);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  g_assert_cmpuint (announced.count, ==, 0);
  /* M18 */
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -120, 0);
  g_list_store_remove (f.store, 2);
  settle (&f);
  g_assert_cmpuint (announced.count, ==, 0);
  /* Closing */
  priel_media_viewer_close (f.viewer);
  settle (&f);
  g_assert_cmpuint (announced.count, ==, 0);
  fixture_done (&f);
}

static void
assert_enabled (Fixture *f,
                gboolean close,
                gboolean prev,
                gboolean next,
                gboolean zin,
                gboolean zout)
{
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.close"), ==, close);
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.previous"), ==, prev);
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.first"), ==, prev);
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.next"), ==, next);
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.last"), ==, next);
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.zoom-in"), ==, zin);
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.zoom-out"), ==, zout);
  g_assert_cmpint (priel_media_viewer_get_action_enabled (f->viewer, "viewer.zoom-reset"), ==, zout);
}

static void
test_enabled_state (void)
{
  Fixture        f;
  PrielMediaView v = { 0, 0, 0, 1, 1, 1, 0, 0 };

  fixture_init (&f);
  open_at (&f, 0);
  assert_enabled (&f, TRUE, FALSE, TRUE, TRUE, FALSE);
  open_at (&f, 2);
  assert_enabled (&f, TRUE, TRUE, TRUE, TRUE, FALSE);
  open_at (&f, 4);
  assert_enabled (&f, TRUE, TRUE, FALSE, TRUE, FALSE);
  v.zoom = 2;
  priel_media_viewer_set_view (f.viewer, &v);
  spin (50);
  assert_enabled (&f, TRUE, TRUE, FALSE, TRUE, TRUE);
  v.zoom = 4;
  priel_media_viewer_set_view (f.viewer, &v);
  spin (50);
  assert_enabled (&f, TRUE, TRUE, FALSE, FALSE, TRUE);
  priel_media_viewer_close (f.viewer);
  settle (&f);
  assert_enabled (&f, TRUE, FALSE, FALSE, FALSE, FALSE);
  fixture_done (&f);
}

static GtkWidget *
find_class (GtkWidget  *w,
            const char *name,
            const char *icon)
{
  for (GtkWidget *c = gtk_widget_get_first_child (w); c; c = gtk_widget_get_next_sibling (c)) {
    GtkWidget *hit = NULL;

    if (gtk_widget_has_css_class (c, name) && GTK_IS_BUTTON (c) &&
        g_strcmp0 (gtk_button_get_icon_name (GTK_BUTTON (c)), icon) == 0)
      hit = c;
    else
      hit = find_class (c, name, icon);
    if (hit)
      return hit;
  }
  return NULL;
}

static void
test_buttons_at_doubled_text_scale (void)
{
  Fixture     f;
  const char *icons[] = { "go-previous-symbolic", "zoom-out-symbolic", "zoom-in-symbolic" };
  int         before = 0;

  fixture_init (&f);
  g_object_get (gtk_settings_get_default (), "gtk-xft-dpi", &before, NULL);
  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 2 * 96 * 1024, NULL);
  open_at (&f, 2);
  priel_media_viewer_set_chrome_visible (f.viewer, TRUE);
  spin (400);
  for (guint i = 0; i < G_N_ELEMENTS (icons); i++) {
    GtkWidget *button = find_class (GTK_WIDGET (f.viewer), "osd", icons[i]);

    g_assert_nonnull (button);
    g_assert_cmpint (gtk_widget_get_width (button), ==, 34);
    g_assert_cmpint (gtk_widget_get_height (button), ==, 34);
  }
  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", before, NULL);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/a11y-media-viewer/role-and-modal", test_role_and_modal);
  g_test_add_func ("/a11y-media-viewer/focus-trap-and-return", test_focus_trap_and_return);
  g_test_add_func ("/a11y-media-viewer/counter-is-the-description", test_counter_is_the_description);
  g_test_add_func ("/a11y-media-viewer/paging-announcements", test_paging_announcements);
  g_test_add_func ("/a11y-media-viewer/zoom-announcements", test_zoom_announcements);
  g_test_add_func ("/a11y-media-viewer/nothing-announced", test_nothing_announced);
  g_test_add_func ("/a11y-media-viewer/enabled-state", test_enabled_state);
  g_test_add_func ("/a11y-media-viewer/buttons-at-doubled-text-scale", test_buttons_at_doubled_text_scale);
  return g_test_run ();
}
