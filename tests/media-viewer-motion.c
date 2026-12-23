/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielMediaViewer's motion table M1 to M20 (docs/design/media-viewer.md) through the test seam:
 * one test per row, the viewer put into a row and driven without a touch. */

#include <adwaita.h>
#include <priel.h>

#include "priel-announce-private.h"
#include "priel-media-viewer-private.h"
#include "priel-test-log.h"

#define ITEMS 5

typedef struct
{
  GtkWidget        *window;
  PrielMediaViewer *viewer;
  GListStore       *store;
  guint             closed;
  guint             announced;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static GtkWidget *
create_item (gpointer item      G_GNUC_UNUSED,
             gpointer user_data G_GNUC_UNUSED)
{
  GtkWidget *picture = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  gtk_widget_set_size_request (picture, 360, 240);
  return picture;
}

static gboolean
tile_func (guint position     G_GNUC_UNUSED,
           graphene_rect_t   *rect,
           gpointer user_data G_GNUC_UNUSED)
{
  graphene_rect_init (rect, 12, 100, 108, 108);
  return TRUE;
}

static void
on_closed (PrielMediaViewer *v G_GNUC_UNUSED,
           gpointer            data)
{
  ((Fixture *) data)->closed++;
}

static void
on_announce (GtkAccessible *a                    G_GNUC_UNUSED,
             const char *m                       G_GNUC_UNUSED,
             GtkAccessibleAnnouncementPriority p G_GNUC_UNUSED,
             gpointer                            data)
{
  ((Fixture *) data)->announced++;
}

static void
fixture_init (Fixture *f,
              gboolean tile)
{
  memset (f, 0, sizeof *f);
  priel_announce_set_hook (on_announce, f);
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE,
                "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  f->store = g_list_store_new (G_TYPE_OBJECT);
  for (int i = 0; i < ITEMS; i++) {
    GObject *o = g_object_new (G_TYPE_OBJECT, NULL);

    g_list_store_append (f->store, o);
    g_object_unref (o);
  }
  f->viewer = PRIEL_MEDIA_VIEWER (priel_media_viewer_new ());
  priel_media_viewer_bind_model (f->viewer, G_LIST_MODEL (f->store), create_item, NULL, NULL);
  if (tile)
    priel_media_viewer_set_tile_func (f->viewer, tile_func, NULL, NULL);
  g_signal_connect (f->viewer, "closed", G_CALLBACK (on_closed), f);
  gtk_widget_set_size_request (GTK_WIDGET (f->viewer), 360, 740);
  gtk_widget_set_halign (GTK_WIDGET (f->viewer), GTK_ALIGN_START);
  gtk_widget_set_valign (GTK_WIDGET (f->viewer), GTK_ALIGN_START);
  f->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (f->window), 400, 780);
  gtk_window_set_child (GTK_WINDOW (f->window), GTK_WIDGET (f->viewer));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (f->viewer)) &&
                               gtk_widget_get_width (GTK_WIDGET (f->viewer)) > 0);
       i++)
    spin (10);
  spin (200);
}

/* Open at POSITION without a motion. */
static void
open_at (Fixture *f,
         guint    position)
{
  PrielMediaView v = { 0, 0, 0, 1, 1, 1, 0, 0 };

  priel_media_viewer_set_position (f->viewer, position);
  priel_media_viewer_set_view (f->viewer, &v);
  spin (50);
  g_assert_true (priel_media_viewer_get_open (f->viewer));
  f->announced = 0;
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

static PrielMediaView
view (Fixture *f)
{
  PrielMediaView v;

  priel_media_viewer_get_view (f->viewer, &v);
  return v;
}

static void
assert_spring (Fixture *f)
{
  PrielMediaMotion m;

  priel_media_viewer_get_motion (f->viewer, &m);
  g_assert_true (m.running);
  g_assert_cmpfloat (m.value_to, ==, 1);
  g_assert_cmpfloat (m.damping, ==, 1);
  g_assert_cmpfloat (m.mass, ==, 1);
  g_assert_cmpfloat (m.stiffness, ==, 1000);
  g_assert_true (m.clamp);
}

static void
assert_rest (Fixture *f,
             guint    position)
{
  PrielMediaView v = view (f);

  g_assert_cmpuint (priel_media_viewer_get_position (f->viewer), ==, position);
  g_assert_cmpfloat (v.page, ==, 0);
  g_assert_cmpfloat (v.dx, ==, 0);
  g_assert_cmpfloat (v.dy, ==, 0);
  g_assert_cmpfloat (v.reveal, ==, 1);
  g_assert_cmpfloat (v.hero, ==, 1);
  g_assert_cmpfloat (v.zoom, ==, 1);
  g_assert_cmpint (priel_media_viewer_get_owner (f->viewer), ==, PRIEL_MEDIA_OWNER_NONE);
}

static void
zoom_view (Fixture *f,
           double   zoom)
{
  PrielMediaView v = { 0, 0, 0, 1, 1, zoom, 0, 0 };

  priel_media_viewer_set_view (f->viewer, &v);
  spin (50);
}

static void
test_m1_open (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, TRUE);
  priel_media_viewer_open_at (f.viewer, 2);
  v = view (&f);
  /* The picture grows out of its tile. */
  g_assert_cmpfloat (v.hero, ==, 0);
  g_assert_cmpfloat (v.reveal, ==, 0);
  assert_spring (&f);
  settle (&f);
  assert_rest (&f, 2);
  g_assert_cmpuint (f.announced, ==, 0);
  fixture_done (&f);
}

static void
test_m1_open_without_tile (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, FALSE);
  priel_media_viewer_open_at (f.viewer, 2);
  v = view (&f);
  /* The picture appears at its fit rect as the backdrop closes. */
  g_assert_cmpfloat (v.hero, ==, 1);
  g_assert_cmpfloat (v.reveal, <, 1);
  assert_spring (&f);
  settle (&f);
  assert_rest (&f, 2);
  fixture_done (&f);
}

static void
test_m1_open_reduced_motion (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, TRUE);
  g_object_set (gtk_settings_get_default (), "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_REDUCE, NULL);
  priel_media_viewer_open_at (f.viewer, 2);
  v = view (&f);
  g_assert_cmpfloat (v.hero, ==, 1);
  settle (&f);
  assert_rest (&f, 2);
  fixture_done (&f);
}

static void
test_m2_paging_follows_finger (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -100, 0);
  g_assert_cmpfloat (view (&f).page, ==, -100);
  priel_media_viewer_move (f.viewer, 60, 0);
  g_assert_cmpfloat (view (&f).page, ==, 60);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  /* Through the band at the first item. */
  open_at (&f, 0);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 100, 0);
  g_assert_cmpfloat (view (&f).page, >, 0);
  g_assert_cmpfloat (view (&f).page, <, 100);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  fixture_done (&f);
}

static void
test_m3_dismiss_follows_finger (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, TRUE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_DISMISS, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 10, 144);
  v = view (&f);
  g_assert_cmpfloat (v.dx, ==, 10);
  g_assert_cmpfloat (v.dy, ==, 144);
  g_assert_cmpfloat_with_epsilon (v.reveal, 0.5, 1e-9);
  priel_media_viewer_move (f.viewer, 0, -50);
  v = view (&f);
  g_assert_cmpfloat (v.dy, ==, 0);
  g_assert_cmpfloat (v.reveal, ==, 1);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  fixture_done (&f);
}

static void
test_m4_pan_hands_surplus_to_paging (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  zoom_view (&f, 2.5);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAN, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 50, 0);
  v = view (&f);
  g_assert_cmpfloat (v.pan_x, ==, 50);
  g_assert_cmpfloat (v.page, ==, 0);
  priel_media_viewer_move (f.viewer, 520, 0);
  v = view (&f);
  /* 2.5 × 360 = 900, so the limit is 270 and the rest is the surplus. */
  g_assert_cmpfloat (v.pan_x, ==, 270);
  g_assert_cmpfloat (v.page, ==, 250);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  fixture_done (&f);
}

static void
test_m5_pinch (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_pinch_begin (f.viewer, 180, 370);
  g_assert_cmpint (priel_media_viewer_get_owner (f.viewer), ==, PRIEL_MEDIA_OWNER_PINCH);
  priel_media_viewer_pinch_scale (f.viewer, 2, 180, 370);
  v = view (&f);
  g_assert_cmpfloat_with_epsilon (v.zoom, 2, 1e-9);
  g_assert_cmpfloat (v.page, ==, 0);
  g_assert_cmpfloat (v.reveal, ==, 1);
  g_assert_cmpfloat (v.hero, ==, 1);
  priel_media_viewer_pinch_scale (f.viewer, 8, 180, 370);
  /* The band: past 4, short of 5. */
  g_assert_cmpfloat (view (&f).zoom, >, 4);
  g_assert_cmpfloat (view (&f).zoom, <, 5);
  priel_media_viewer_pinch_end (f.viewer);
  settle (&f);
  fixture_done (&f);
}

static void
test_m6_paging_commits (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -200, 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  assert_spring (&f);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, 2);
  settle (&f);
  /* M8 */
  assert_rest (&f, 3);
  g_assert_cmpuint (f.announced, ==, 1);
  fixture_done (&f);
}

static void
test_m7_paging_cancels (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -40, 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  assert_spring (&f);
  settle (&f);
  assert_rest (&f, 2);
  g_assert_cmpuint (f.announced, ==, 0);
  fixture_done (&f);
}

static void
test_m9_m10_dismiss_commits (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, TRUE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_DISMISS, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 0, 150);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  assert_spring (&f);
  g_assert_cmpuint (priel_media_viewer_get_haptic_count (f.viewer, EBB_HAPTIC_COMMIT), ==, 1);
  g_assert_cmpuint (f.closed, ==, 0);
  settle (&f);
  /* M10 */
  v = view (&f);
  g_assert_false (priel_media_viewer_get_open (f.viewer));
  g_assert_cmpuint (f.closed, ==, 1);
  g_assert_cmpfloat (v.reveal, ==, 0);
  g_assert_cmpuint (f.announced, ==, 0);
  fixture_done (&f);
}

static void
test_m9_without_tile_fades_where_it_stands (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_DISMISS, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 0, 150);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  g_assert_cmpfloat (view (&f).dy, ==, 150);
  spin (30);
  g_assert_cmpfloat (view (&f).dy, ==, 150);
  settle (&f);
  g_assert_cmpuint (f.closed, ==, 1);
  fixture_done (&f);
}

static void
test_m11_dismiss_cancels (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_DISMISS, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 0, 100);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  assert_spring (&f);
  settle (&f);
  assert_rest (&f, 2);
  g_assert_true (priel_media_viewer_get_open (f.viewer));
  g_assert_cmpuint (f.closed, ==, 0);
  g_assert_cmpuint (priel_media_viewer_get_haptic_count (f.viewer, EBB_HAPTIC_COMMIT), ==, 0);
  g_assert_cmpuint (f.announced, ==, 0);
  fixture_done (&f);
}

static void
test_m12_pinch_ends_inside_limits (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_pinch_begin (f.viewer, 180, 370);
  priel_media_viewer_pinch_scale (f.viewer, 1.0005, 180, 370);
  priel_media_viewer_pinch_end (f.viewer);
  settle (&f);
  assert_rest (&f, 2);
  g_assert_cmpfloat (view (&f).pan_x, ==, 0);
  g_assert_cmpfloat (view (&f).pan_y, ==, 0);
  g_assert_cmpuint (f.announced, ==, 1);

  priel_media_viewer_pinch_begin (f.viewer, 180, 370);
  priel_media_viewer_pinch_scale (f.viewer, 2, 180, 370);
  priel_media_viewer_pinch_end (f.viewer);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 2, 1e-6);
  g_assert_cmpfloat_with_epsilon (priel_media_viewer_get_zoom (f.viewer), 2, 1e-6);
  fixture_done (&f);
}

static void
test_m13_pinch_ends_in_the_band (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_pinch_begin (f.viewer, 180, 370);
  priel_media_viewer_pinch_scale (f.viewer, 6, 180, 370);
  priel_media_viewer_pinch_end (f.viewer);
  assert_spring (&f);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 4, 1e-6);

  priel_media_viewer_pinch_begin (f.viewer, 180, 370);
  priel_media_viewer_pinch_scale (f.viewer, 0.1, 180, 370);
  g_assert_cmpfloat (view (&f).zoom, <, 1);
  g_assert_cmpfloat (view (&f).zoom, >, 0.8);
  priel_media_viewer_pinch_end (f.viewer);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 1, 1e-6);
  fixture_done (&f);
}

static void
test_m15_zoom_actions (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-in", NULL);
  assert_spring (&f);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 1.5, 1e-6);
  g_assert_cmpuint (f.announced, ==, 1);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-in", NULL);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 2.25, 1e-6);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-out", NULL);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 1.5, 1e-6);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-reset", NULL);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 1, 1e-6);
  for (int i = 0; i < 8; i++) {
    gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-in", NULL);
    settle (&f);
  }
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 4, 1e-6);
  fixture_done (&f);
}

static void
test_m16_claim_during_a_settle (void)
{
  Fixture          f;
  PrielMediaMotion m;
  PrielMediaView   before, after;

  fixture_init (&f, TRUE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_DISMISS, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 0, 100);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  spin (40);
  priel_media_viewer_get_motion (f.viewer, &m);
  g_assert_true (m.running);
  before = view (&f);
  g_assert_cmpfloat (before.dy, >, 0);
  g_assert_cmpfloat (before.dy, <, 100);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_get_motion (f.viewer, &m);
  g_assert_false (m.running);
  after = view (&f);
  g_assert_cmpfloat (after.dy, ==, before.dy);
  g_assert_cmpfloat (after.reveal, ==, before.reveal);
  priel_media_viewer_move (f.viewer, -30, 0);
  g_assert_cmpfloat (view (&f).page, ==, -30);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  fixture_done (&f);
}

static void
test_m17_cancel (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -250, 0);
  priel_media_viewer_cancel (f.viewer);
  assert_spring (&f);
  settle (&f);
  assert_rest (&f, 2);
  g_assert_cmpuint (f.announced, ==, 0);

  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_DISMISS, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 0, 200);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  assert_rest (&f, 2);
  g_assert_true (priel_media_viewer_get_open (f.viewer));
  g_assert_cmpuint (priel_media_viewer_get_haptic_count (f.viewer, EBB_HAPTIC_COMMIT), ==, 0);
  g_assert_cmpuint (f.announced, ==, 0);
  fixture_done (&f);
}

static void
test_m18_drop (void)
{
  Fixture          f;
  PrielMediaMotion m;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -120, 0);
  g_list_store_remove (f.store, 2);
  priel_media_viewer_get_motion (f.viewer, &m);
  g_assert_false (m.running);
  g_assert_cmpint (priel_media_viewer_get_owner (f.viewer), ==, PRIEL_MEDIA_OWNER_NONE);
  g_assert_cmpfloat (view (&f).page, ==, 0);
  g_assert_cmpuint (f.announced, ==, 0);

  /* The same during a settle. */
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -200, 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  g_list_store_remove (f.store, priel_media_viewer_get_position (f.viewer));
  priel_media_viewer_get_motion (f.viewer, &m);
  g_assert_false (m.running);
  g_assert_cmpfloat (view (&f).page, ==, 0);
  g_assert_cmpuint (f.announced, ==, 0);
  fixture_done (&f);
}

static void
test_m19_unmapped (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, -200, 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  gtk_widget_set_visible (f.window, FALSE);
  spin (100);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, 3);
  g_assert_cmpfloat (view (&f).page, ==, 0);
  fixture_done (&f);
}

static void
test_m20_chrome (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  priel_media_viewer_set_chrome_visible (f.viewer, TRUE);
  g_assert_true (priel_media_viewer_get_chrome_visible (f.viewer));
  /* It hides at the claim and is back at the landing of a page turn. */
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAGING, EBB_DEVICE_TOUCHSCREEN);
  g_assert_false (priel_media_viewer_get_chrome_visible (f.viewer));
  priel_media_viewer_move (f.viewer, -200, 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  settle (&f);
  g_assert_true (priel_media_viewer_get_chrome_visible (f.viewer));
  /* The zoom actions leave it as it is. */
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-in", NULL);
  settle (&f);
  g_assert_true (priel_media_viewer_get_chrome_visible (f.viewer));
  fixture_done (&f);
}

/* ---- what the review of 2026-12-23 found ---- */

/* The rest view of a page turn that is taken back has the pan inside its limits. */
static void
test_pan_ends_inside_its_limits (void)
{
  Fixture        f;
  PrielMediaView v;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  zoom_view (&f, 4);
  priel_media_viewer_claim (f.viewer, PRIEL_MEDIA_OWNER_PAN, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 600, 400);
  v = view (&f);
  g_assert_cmpfloat (v.page, >, 0);
  g_assert_cmpfloat (v.pan_y, >, 110);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  settle (&f);
  v = view (&f);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, 2);
  g_assert_cmpfloat (v.page, ==, 0);
  /* A picture of 240 px at 4 in a viewer of 740 px. */
  g_assert_cmpfloat_with_epsilon (v.pan_y, 110, 1);
  fixture_done (&f);
}

/* M16: the finger that catches a return from the band finds the view as it is, and the next
 * movement goes on from there. */
static void
test_m16_catches_the_band (gconstpointer data)
{
  Fixture          f;
  PrielMediaMotion m;
  PrielMediaView   before, after;
  gboolean         pan = GPOINTER_TO_INT (data);
  PrielMediaOwner  owner = pan ? PRIEL_MEDIA_OWNER_PAN : PRIEL_MEDIA_OWNER_PAGING;

  fixture_init (&f, FALSE);
  open_at (&f, 0);
  if (pan)
    zoom_view (&f, 4);
  priel_media_viewer_claim (f.viewer, owner, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, pan ? 540 + 300 : 300, pan ? 110 + 300 : 0);
  priel_media_viewer_release (f.viewer, 0, 0, EBB_DEVICE_TOUCHSCREEN);
  spin (30);
  priel_media_viewer_get_motion (f.viewer, &m);
  g_assert_true (m.running);
  before = view (&f);
  g_assert_cmpfloat (before.page, >, 10);
  priel_media_viewer_claim (f.viewer, owner, EBB_DEVICE_TOUCHSCREEN);
  priel_media_viewer_move (f.viewer, 0, 0);
  after = view (&f);
  g_assert_cmpfloat_with_epsilon (after.page + after.pan_x, before.page + before.pan_x, 0.01);
  g_assert_cmpfloat_with_epsilon (after.pan_y, before.pan_y, 0.01);
  priel_media_viewer_cancel (f.viewer);
  settle (&f);
  fixture_done (&f);
}

/* Four presses from fit reach the maximum, however fast they come. */
static void
test_m15_fast_presses (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  open_at (&f, 2);
  for (int i = 0; i < 4; i++) {
    gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-in", NULL);
    spin (20);
  }
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 4, 1e-6);
  g_assert_cmpuint (f.announced, ==, 1);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-out", NULL);
  spin (20);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-out", NULL);
  settle (&f);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 4 / 2.25, 1e-6);
  fixture_done (&f);
}

/* A zoom while the viewer still opens or turns the page finishes that first: the chrome comes back
 * and the page is turned. */
static void
test_m15_during_a_settle (gconstpointer data)
{
  Fixture  f;
  gboolean page = GPOINTER_TO_INT (data);

  fixture_init (&f, TRUE);
  if (page) {
    open_at (&f, 2);
    priel_media_viewer_set_chrome_visible (f.viewer, TRUE);
    gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.next", NULL);
  } else {
    priel_media_viewer_open_at (f.viewer, 3);
  }
  spin (30);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.zoom-in", NULL);
  settle (&f);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, 3);
  g_assert_cmpfloat_with_epsilon (view (&f).zoom, 1.5, 1e-6);
  g_assert_cmpfloat (view (&f).hero, ==, 1);
  g_assert_true (priel_media_viewer_get_chrome_visible (f.viewer));
  fixture_done (&f);
}

/* A page turn by a key while the viewer closes does not bring it back to life. */
static void
test_step_while_closing (void)
{
  Fixture          f;
  PrielMediaMotion m;

  fixture_init (&f, TRUE);
  open_at (&f, 2);
  priel_media_viewer_close (f.viewer);
  spin (30);
  gtk_widget_activate_action (GTK_WIDGET (f.viewer), "viewer.next", NULL);
  priel_media_viewer_get_motion (f.viewer, &m);
  g_assert_false (m.running);
  g_assert_false (priel_media_viewer_get_open (f.viewer));
  g_assert_null (priel_media_viewer_get_item_widget (f.viewer, 0));
  g_assert_cmpuint (f.closed, ==, 1);
  spin (400);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, 2);
  g_assert_cmpuint (f.closed, ==, 1);
  fixture_done (&f);
}

/* Closing again, or closing a viewer that is still fading in, goes on from what shows. */
static void
test_close_goes_on (gconstpointer data)
{
  Fixture        f;
  PrielMediaView before;
  double         opacity;
  gboolean       opening = GPOINTER_TO_INT (data);

  fixture_init (&f, FALSE);
  if (opening) {
    priel_media_viewer_open_at (f.viewer, 2);
  } else {
    open_at (&f, 2);
    priel_media_viewer_close (f.viewer);
  }
  spin (50);
  before = view (&f);
  opacity = gtk_widget_get_opacity (priel_media_viewer_get_item_widget (f.viewer, 0));
  g_assert_cmpfloat (before.reveal, >, 0.05);
  g_assert_cmpfloat (before.reveal, <, 0.95);
  priel_media_viewer_close (f.viewer);
  /* Into the next frames, and never brighter than it was. */
  for (int i = 0; i < 40; i++) {
    spin (2);
    if (!priel_media_viewer_get_open (f.viewer))
      break;
    g_assert_cmpfloat (gtk_widget_get_opacity (priel_media_viewer_get_item_widget (f.viewer, 0)), <=, opacity + 0.01);
  }
  settle (&f);
  g_assert_false (priel_media_viewer_get_open (f.viewer));
  g_assert_cmpuint (f.closed, ==, 1);
  fixture_done (&f);
}

static void
count_notify (guint *count)
{
  (*count)++;
}

/* The app takes items away, and position follows. */
static void
test_model_changes (void)
{
  Fixture f;
  guint   notified = 0;

  fixture_init (&f, FALSE);

  /* The last item goes while it shows. */
  open_at (&f, ITEMS - 1);
  g_signal_connect_swapped (f.viewer, "notify::position", G_CALLBACK (count_notify), &notified);
  g_list_store_remove (f.store, ITEMS - 1);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, ITEMS - 2);
  g_assert_cmpuint (notified, ==, 1);

  /* An item before it goes. */
  g_list_store_remove (f.store, 0);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, ITEMS - 3);
  g_assert_cmpuint (notified, ==, 2);

  /* The item that shows goes with the ones before it, and others come: what is at the position now
   * shows, and the position does not move. */
  priel_media_viewer_set_position (f.viewer, 1);
  notified = 0;
  {
    GObject *more[4];

    for (int i = 0; i < 4; i++)
      more[i] = g_object_new (G_TYPE_OBJECT, NULL);
    g_list_store_splice (f.store, 0, 2, (gpointer *) more, 4);
    for (int i = 0; i < 4; i++)
      g_object_unref (more[i]);
  }
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, 1);
  g_assert_cmpuint (notified, ==, 0);
  fixture_done (&f);
}

/* A model that grows around the item that shows leaves it alone: the same widget, the same zoom. */
static void
test_model_grows (void)
{
  Fixture    f;
  GtkWidget *item;
  GObject   *more = g_object_new (G_TYPE_OBJECT, NULL);

  fixture_init (&f, FALSE);
  open_at (&f, ITEMS - 1);
  zoom_view (&f, 2);
  item = priel_media_viewer_get_item_widget (f.viewer, 0);
  g_list_store_append (f.store, more);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, ITEMS - 1);
  g_assert_true (priel_media_viewer_get_action_enabled (f.viewer, "viewer.next"));
  /* At its own position it comes before the item. */
  g_list_store_insert (f.store, ITEMS - 1, more);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, ITEMS);
  g_list_store_insert (f.store, 0, more);
  g_assert_cmpuint (priel_media_viewer_get_position (f.viewer), ==, ITEMS + 1);
  g_assert_true (priel_media_viewer_get_item_widget (f.viewer, 0) == item);
  g_assert_cmpfloat (view (&f).zoom, ==, 2);
  g_object_unref (more);
  fixture_done (&f);
}

/* The item function gives its reference away, floating or not. */
static GtkWidget *
create_owned_item (gpointer item G_GNUC_UNUSED,
                   gpointer      data)
{
  GtkWidget *widget = g_object_ref_sink (gtk_label_new ("picture"));

  *(GtkWidget **) data = widget;
  g_object_add_weak_pointer (G_OBJECT (widget), data);
  return widget;
}

static void
test_item_is_not_leaked (void)
{
  Fixture    f;
  GtkWidget *item = NULL;

  fixture_init (&f, FALSE);
  priel_media_viewer_bind_model (f.viewer, G_LIST_MODEL (f.store), create_owned_item, &item, NULL);
  open_at (&f, 0);
  g_assert_nonnull (item);
  priel_media_viewer_close (f.viewer);
  settle (&f);
  g_assert_false (priel_media_viewer_get_open (f.viewer));
  g_assert_null (item);
  fixture_done (&f);
}

/* The app may let go of the last reference as soon as it hears that the viewer closed. */
static void
drop_viewer (PrielMediaViewer **viewer)
{
  g_clear_object (viewer);
}

static void
test_dropped_while_closing (gconstpointer data)
{
  g_auto (GStrv) how = g_strsplit (data, "/", 2);
  GListStore       *store = g_list_store_new (G_TYPE_OBJECT);
  GObject          *item = g_object_new (G_TYPE_OBJECT, NULL);
  PrielMediaViewer *viewer = g_object_ref_sink (PRIEL_MEDIA_VIEWER (priel_media_viewer_new ()));

  g_list_store_append (store, item);
  priel_media_viewer_bind_model (viewer, G_LIST_MODEL (store), create_item, NULL, NULL);
  priel_media_viewer_open_at (viewer, 0);
  g_assert_true (priel_media_viewer_get_open (viewer));
  g_signal_connect_data (viewer, how[0], G_CALLBACK (drop_viewer), &viewer, NULL, G_CONNECT_SWAPPED);
  if (g_str_equal (how[1], "model"))
    priel_media_viewer_bind_model (viewer, NULL, NULL, NULL, NULL);
  else if (g_str_equal (how[1], "empty"))
    g_list_store_remove_all (store);
  else
    priel_media_viewer_close (viewer);
  g_assert_null (viewer);
  g_object_unref (item);
  g_object_unref (store);
}

/* A closed viewer covers nothing and takes no focus. */
static void
test_closed_takes_no_focus (void)
{
  Fixture f;

  fixture_init (&f, FALSE);
  g_assert_false (gtk_widget_grab_focus (GTK_WIDGET (f.viewer)));
  g_assert_false (gtk_widget_child_focus (GTK_WIDGET (f.viewer), GTK_DIR_TAB_FORWARD));
  open_at (&f, 2);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == GTK_WIDGET (f.viewer));
  priel_media_viewer_close (f.viewer);
  settle (&f);
  g_assert_null (gtk_window_get_focus (GTK_WINDOW (f.window)));
  g_assert_false (gtk_widget_grab_focus (GTK_WIDGET (f.viewer)));
  fixture_done (&f);
}

/* The app shows the viewer and opens it in one go: the picture grows out of its tile all the same,
 * and the app is asked for the tile when there is one to measure. */
static gboolean
tile_needs_a_size (guint position   G_GNUC_UNUSED,
                   graphene_rect_t *rect,
                   gpointer         data)
{
  Fixture *f = data;

  if (gtk_widget_get_width (GTK_WIDGET (f->viewer)) == 0)
    return FALSE;
  graphene_rect_init (rect, 12, 100, 108, 108);
  return TRUE;
}

static void
test_open_without_a_size (void)
{
  Fixture          f;
  PrielMediaMotion m;
  GtkWidget       *viewer;
  double           hero = 1;

  fixture_init (&f, FALSE);
  viewer = g_object_ref (GTK_WIDGET (f.viewer));
  gtk_window_set_child (GTK_WINDOW (f.window), NULL);
  g_object_unref (viewer);
  f.viewer = PRIEL_MEDIA_VIEWER (priel_media_viewer_new ());
  priel_media_viewer_bind_model (f.viewer, G_LIST_MODEL (f.store), create_item, NULL, NULL);
  priel_media_viewer_set_tile_func (f.viewer, tile_needs_a_size, &f, NULL);
  gtk_window_set_child (GTK_WINDOW (f.window), GTK_WIDGET (f.viewer));
  priel_media_viewer_open_at (f.viewer, 2);
  g_assert_true (priel_media_viewer_get_open (f.viewer));
  for (int i = 0; i < 100; i++) {
    spin (4);
    priel_media_viewer_get_motion (f.viewer, &m);
    if (m.running && gtk_widget_get_width (GTK_WIDGET (f.viewer)) > 0)
      hero = MIN (hero, view (&f).hero);
  }
  g_assert_cmpfloat (hero, <, 0.5);
  settle (&f);
  assert_rest (&f, 2);
  g_assert_true (priel_media_viewer_get_chrome_visible (f.viewer));
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/media-viewer-motion/m1-open", test_m1_open);
  g_test_add_func ("/media-viewer-motion/m1-open-without-tile", test_m1_open_without_tile);
  g_test_add_func ("/media-viewer-motion/m1-open-reduced-motion", test_m1_open_reduced_motion);
  g_test_add_func ("/media-viewer-motion/m2-paging-follows-finger", test_m2_paging_follows_finger);
  g_test_add_func ("/media-viewer-motion/m3-dismiss-follows-finger", test_m3_dismiss_follows_finger);
  g_test_add_func ("/media-viewer-motion/m4-pan-hands-surplus-to-paging", test_m4_pan_hands_surplus_to_paging);
  g_test_add_func ("/media-viewer-motion/m5-pinch", test_m5_pinch);
  g_test_add_func ("/media-viewer-motion/m6-m8-paging-commits", test_m6_paging_commits);
  g_test_add_func ("/media-viewer-motion/m7-paging-cancels", test_m7_paging_cancels);
  g_test_add_func ("/media-viewer-motion/m9-m10-dismiss-commits", test_m9_m10_dismiss_commits);
  g_test_add_func ("/media-viewer-motion/m9-without-tile", test_m9_without_tile_fades_where_it_stands);
  g_test_add_func ("/media-viewer-motion/m11-dismiss-cancels", test_m11_dismiss_cancels);
  g_test_add_func ("/media-viewer-motion/m12-pinch-ends-inside-limits", test_m12_pinch_ends_inside_limits);
  g_test_add_func ("/media-viewer-motion/m13-pinch-ends-in-the-band", test_m13_pinch_ends_in_the_band);
  g_test_add_func ("/media-viewer-motion/m15-zoom-actions", test_m15_zoom_actions);
  g_test_add_func ("/media-viewer-motion/m16-claim-during-a-settle", test_m16_claim_during_a_settle);
  g_test_add_func ("/media-viewer-motion/m17-cancel", test_m17_cancel);
  g_test_add_func ("/media-viewer-motion/m18-drop", test_m18_drop);
  g_test_add_func ("/media-viewer-motion/m19-unmapped", test_m19_unmapped);
  g_test_add_func ("/media-viewer-motion/m20-chrome", test_m20_chrome);
  g_test_add_func ("/media-viewer-motion/pan-ends-inside-its-limits", test_pan_ends_inside_its_limits);
  g_test_add_data_func ("/media-viewer-motion/m16-catches-the-band/paging", GINT_TO_POINTER (0), test_m16_catches_the_band);
  g_test_add_data_func ("/media-viewer-motion/m16-catches-the-band/pan", GINT_TO_POINTER (1), test_m16_catches_the_band);
  g_test_add_func ("/media-viewer-motion/m15-fast-presses", test_m15_fast_presses);
  g_test_add_data_func ("/media-viewer-motion/m15-during-a-settle/open", GINT_TO_POINTER (0), test_m15_during_a_settle);
  g_test_add_data_func ("/media-viewer-motion/m15-during-a-settle/page", GINT_TO_POINTER (1), test_m15_during_a_settle);
  g_test_add_func ("/media-viewer-motion/step-while-closing", test_step_while_closing);
  g_test_add_data_func ("/media-viewer-motion/close-goes-on/closing", GINT_TO_POINTER (0), test_close_goes_on);
  g_test_add_data_func ("/media-viewer-motion/close-goes-on/opening", GINT_TO_POINTER (1), test_close_goes_on);
  g_test_add_func ("/media-viewer-motion/model-changes", test_model_changes);
  g_test_add_func ("/media-viewer-motion/model-grows", test_model_grows);
  g_test_add_func ("/media-viewer-motion/item-is-not-leaked", test_item_is_not_leaked);
  g_test_add_data_func ("/media-viewer-motion/dropped-while-closing/closed/close", "closed/close", test_dropped_while_closing);
  g_test_add_data_func ("/media-viewer-motion/dropped-while-closing/closed/model", "closed/model", test_dropped_while_closing);
  g_test_add_data_func ("/media-viewer-motion/dropped-while-closing/closed/empty", "closed/empty", test_dropped_while_closing);
  g_test_add_data_func ("/media-viewer-motion/dropped-while-closing/notify/close", "notify::open/close", test_dropped_while_closing);
  g_test_add_data_func ("/media-viewer-motion/dropped-while-closing/notify/model", "notify::open/model", test_dropped_while_closing);
  g_test_add_data_func ("/media-viewer-motion/dropped-while-closing/notify/empty", "notify::open/empty", test_dropped_while_closing);
  g_test_add_func ("/media-viewer-motion/closed-takes-no-focus", test_closed_takes_no_focus);
  g_test_add_func ("/media-viewer-motion/open-without-a-size", test_open_without_a_size);
  return g_test_run ();
}
