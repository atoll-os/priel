/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The large title of the Contacts page, the tap on its header and the index strip (P83), and the same
 * large title and tap on the root pages of Messages, Settings and Photos, and the tap alone on Clock (P84). The
 * header title's opacity follows the scroll position both ways; a tap brings the list to the top,
 * from rest and from a fling; the strip names the section under a finger and the list goes there;
 * it sits on the trailing side, mirrored in a right-to-left locale. */

#include <adwaita.h>
#include <priel.h>

#include "demo-clock.h"
#include "demo-contact.h"
#include "demo-contacts.h"
#include "demo-index-strip.h"
#include "demo-messages.h"
#include "demo-photos.h"
#include "demo-settings.h"
#include "priel-demo-window.h"
#include "priel-pinned-header-private.h"
#include "priel-scroll-view-private.h"
#include "priel-test-log.h"

typedef struct
{
  PrielDemoWindow  *window;
  DemoContacts     *page;
  DemoContactsParts parts;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
fixture_init (Fixture *f,
              gboolean reduced)
{
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE,
                "gtk-interface-reduced-motion", reduced ? GTK_REDUCED_MOTION_REDUCE : GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  f->window = priel_demo_window_new (NULL, 0, NULL);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  spin (500);
  f->page = DEMO_CONTACTS (priel_demo_window_open_app (f->window, "contacts"));
  spin (800);
  demo_contacts_get_parts (f->page, &f->parts);
}

static void
fixture_done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
  gtk_widget_set_default_direction (GTK_TEXT_DIR_LTR);
  g_object_set (gtk_settings_get_default (), "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
}

static void
scroll_to (Fixture *f,
           double   value)
{
  gtk_adjustment_set_value (f->parts.all_vadjustment, value);
  spin (150);
}

/* The bottom edge of the large title in the scroller's own coordinates. */
static double
title_bottom (Fixture *f)
{
  GtkWidget      *label = demo_large_title_get_label (f->parts.large_title);
  graphene_rect_t bounds;

  g_assert_nonnull (label);
  g_assert_true (gtk_widget_compute_bounds (label, f->parts.all_scroller, &bounds));

  return bounds.origin.y + bounds.size.height;
}

static void
test_title_follows_scroll (gconstpointer data)
{
  Fixture  f;
  double   bottom, fade = 16;
  gboolean reduced = GPOINTER_TO_INT (data);

  fixture_init (&f, reduced);
  scroll_to (&f, 0);
  g_assert_cmpfloat (demo_large_title_get_progress (f.parts.large_title), ==, 0);
  g_assert_cmpfloat (gtk_widget_get_opacity (f.parts.title_widget), ==, 0);
  bottom = title_bottom (&f);
  g_assert_cmpfloat (bottom, >, fade);

  /* Half way through the fade. */
  scroll_to (&f, bottom - fade / 2);
  if (reduced)
    g_assert_cmpfloat (demo_large_title_get_progress (f.parts.large_title), ==, 0);
  else
    g_assert_cmpfloat (fabs (demo_large_title_get_progress (f.parts.large_title) - 0.5), <, 0.15);

  scroll_to (&f, bottom + 40);
  g_assert_cmpfloat (demo_large_title_get_progress (f.parts.large_title), ==, 1);
  g_assert_cmpfloat (gtk_widget_get_opacity (f.parts.title_widget), ==, 1);

  /* And back: the same value gives the same state. */
  scroll_to (&f, bottom - fade / 2);
  if (reduced)
    g_assert_cmpfloat (demo_large_title_get_progress (f.parts.large_title), ==, 0);
  else
    g_assert_cmpfloat (fabs (demo_large_title_get_progress (f.parts.large_title) - 0.5), <, 0.15);
  scroll_to (&f, 0);
  g_assert_cmpfloat (demo_large_title_get_progress (f.parts.large_title), ==, 0);

  /* The other pages have no large title: the bar title shows. */
  adw_view_stack_set_visible_child_name (f.parts.stack, "favourites");
  spin (200);
  g_assert_cmpfloat (demo_large_title_get_progress (f.parts.large_title), ==, 1);
  fixture_done (&f);
}

static void
test_header_tap (gconstpointer data)
{
  Fixture  f;
  gboolean fling = GPOINTER_TO_INT (data);

  fixture_init (&f, FALSE);
  scroll_to (&f, 1800);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.parts.all_vadjustment), >, 1000);

  if (fling) {
    priel_scroll_view_start_fling (PRIEL_SCROLL_VIEW (f.parts.all_scroller), GTK_ORIENTATION_VERTICAL, 4000);
    spin (100);
    g_assert_cmpint (priel_scroll_view_get_motion (PRIEL_SCROLL_VIEW (f.parts.all_scroller), GTK_ORIENTATION_VERTICAL), ==,
                     PRIEL_SCROLL_MOTION_FLING);
  }
  demo_large_title_scroll_to_top (f.parts.large_title);
  g_assert_cmpint (priel_scroll_view_get_motion (PRIEL_SCROLL_VIEW (f.parts.all_scroller), GTK_ORIENTATION_VERTICAL), ==,
                   PRIEL_SCROLL_MOTION_SCROLL_TO);
  spin (60);
  /* Smooth: it is on its way and not there yet. */
  g_assert_cmpfloat (gtk_adjustment_get_value (f.parts.all_vadjustment), >, 0);
  for (int i = 0; i < 300 && priel_scroll_view_get_motion (PRIEL_SCROLL_VIEW (f.parts.all_scroller), GTK_ORIENTATION_VERTICAL) != PRIEL_SCROLL_MOTION_NONE; i++)
    spin (20);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.parts.all_vadjustment), ==, 0);
  g_assert_cmpint (priel_scroll_view_get_motion (PRIEL_SCROLL_VIEW (f.parts.all_scroller), GTK_ORIENTATION_VERTICAL), ==,
                   PRIEL_SCROLL_MOTION_NONE);
  fixture_done (&f);
}

static void
test_header_tap_reduced (void)
{
  Fixture f;

  fixture_init (&f, TRUE);
  scroll_to (&f, 1800);
  demo_large_title_scroll_to_top (f.parts.large_title);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.parts.all_vadjustment), ==, 0);
  fixture_done (&f);
}

/* The keyboard: Home in the list moves its focus to the first row, which leaves the large title
 * above it. The list's own key handling is not repeated; what follows it reaches the top. */
static void
test_home_key (void)
{
  Fixture     f;
  GListModel *controllers;
  guint       n_keys = 0;

  fixture_init (&f, FALSE);
  scroll_to (&f, 1800);
  g_assert_true (gtk_widget_activate_action (f.parts.all_list, "list.scroll-to-item", "u", 0));
  spin (100);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.parts.all_vadjustment), >, 0);

  controllers = gtk_widget_observe_controllers (f.parts.all_list);
  for (guint i = 0; i < g_list_model_get_n_items (controllers); i++) {
    g_autoptr (GtkEventController) c = g_list_model_get_item (controllers, i);

    if (GTK_IS_EVENT_CONTROLLER_KEY (c) && gtk_event_controller_get_propagation_phase (c) == GTK_PHASE_CAPTURE) {
      gboolean handled = FALSE;

      n_keys++;
      g_signal_emit_by_name (c, "key-pressed", GDK_KEY_Home, 0, 0, &handled);
    }
  }
  g_object_unref (controllers);
  g_assert_cmpuint (n_keys, >, 0);
  spin (50);
  for (int i = 0; i < 300 && priel_scroll_view_get_motion (PRIEL_SCROLL_VIEW (f.parts.all_scroller), GTK_ORIENTATION_VERTICAL) != PRIEL_SCROLL_MOTION_NONE; i++)
    spin (20);
  spin (100);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.parts.all_vadjustment), ==, 0);
  fixture_done (&f);
}

static void
test_strip_maps_and_jumps (void)
{
  Fixture         f;
  DemoIndexStrip *strip;
  int             height;
  const char     *first, *last, *letter;

  fixture_init (&f, FALSE);
  strip = DEMO_INDEX_STRIP (f.parts.index_strip);
  height = gtk_widget_get_height (f.parts.index_strip);
  g_assert_cmpint (height, >, 100);
  first = demo_index_strip_get_letter_at (strip, 0);
  last = demo_index_strip_get_letter_at (strip, height - 1);
  g_assert_nonnull (first);
  g_assert_cmpstr (first, !=, last);
  g_assert_cmpstr (demo_index_strip_get_letter_at (strip, -50), ==, first);
  g_assert_cmpstr (demo_index_strip_get_letter_at (strip, height + 50), ==, last);

  /* A touch on a letter's band names it and takes the list to its section. */
  demo_index_strip_press (strip, 0, TRUE);
  demo_index_strip_touch (strip, height * 0.5);
  letter = demo_index_strip_get_letter (strip);
  g_assert_cmpstr (letter, ==, demo_index_strip_get_letter_at (strip, height * 0.5));
  spin (400);
  g_assert_cmpuint (demo_index_strip_get_n_ticks (strip), ==, 2);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.parts.all_vadjustment), >, 100);
  /* The header at the top of the list is the letter's. */
  {
    const char *top = NULL;

    for (GtkWidget *t = gtk_widget_get_first_child (f.parts.all_list); t; t = gtk_widget_get_next_sibling (t)) {
      GtkWidget      *inner = gtk_widget_get_first_child (t);
      GtkWidget      *heading = inner ? g_object_get_data (G_OBJECT (inner), "heading") : NULL;
      graphene_rect_t bounds;

      if (heading && gtk_widget_get_child_visible (t) && gtk_widget_compute_bounds (t, f.parts.all_list, &bounds) &&
          fabs (bounds.origin.y) < 2)
        top = gtk_button_get_label (GTK_BUTTON (heading));
    }
    g_test_message ("letter %s, top %s, value %f", letter, top, gtk_adjustment_get_value (f.parts.all_vadjustment));
    g_assert_cmpstr (top, ==, letter);
  }

  /* The same letter again is not a change: no tick. */
  demo_index_strip_touch (strip, height * 0.5 + 1);
  g_assert_cmpuint (demo_index_strip_get_n_ticks (strip), ==, 2);
  demo_index_strip_release (strip);
  g_assert_null (demo_index_strip_get_letter (strip));

  /* A pointer has no haptic. */
  demo_index_strip_press (strip, 1, FALSE);
  g_assert_cmpuint (demo_index_strip_get_n_ticks (strip), ==, 2);
  demo_index_strip_release (strip);
  fixture_done (&f);
}

static void
test_strip_side (gconstpointer data)
{
  Fixture         f;
  graphene_rect_t bounds;
  gboolean        rtl = GPOINTER_TO_INT (data);
  double          width;

  if (rtl)
    gtk_widget_set_default_direction (GTK_TEXT_DIR_RTL);
  fixture_init (&f, FALSE);
  width = gtk_widget_get_width (GTK_WIDGET (f.window));
  g_assert_true (gtk_widget_compute_bounds (f.parts.index_strip, GTK_WIDGET (f.window), &bounds));
  g_test_message ("strip x %f w %f of %f", bounds.origin.x, bounds.size.width, width);
  if (rtl) {
    g_assert_cmpfloat (bounds.origin.x, <, 8);
    /* Not on the leading edge, which is the right one now: the back swipe's 32 px are free. */
    g_assert_cmpfloat (bounds.origin.x + bounds.size.width, <, width - 32);
  } else {
    g_assert_cmpfloat (bounds.origin.x + bounds.size.width, >, width - 8);
    g_assert_cmpfloat (bounds.origin.x, >, 32);
  }
  fixture_done (&f);
}

/* ---- the other apps (P84) ---- */

typedef enum {
  APP_MESSAGES,
  APP_SETTINGS,
  APP_PHOTOS,
  APP_CLOCK,
} AppKind;

static const char *const app_ids[] = { "messages", "settings", "photos", "clock" };

typedef struct
{
  PrielDemoWindow *window;
  GtkWidget       *page;
  GtkWidget       *scroller;
  GtkAdjustment   *adjustment;
  GtkWidget       *title_widget;
  DemoLargeTitle  *large;
} App;

static void
app_parts (App    *a,
           AppKind kind)
{
  switch (kind) {
  case APP_MESSAGES: {
    DemoMessagesParts p;

    demo_messages_get_parts (DEMO_MESSAGES (a->page), &p);
    a->scroller = p.scroller, a->adjustment = p.vadjustment, a->title_widget = p.title_widget, a->large = p.large_title;
    break;
  }
  case APP_SETTINGS: {
    DemoSettingsParts p;

    demo_settings_get_parts (DEMO_SETTINGS (a->page), &p);
    a->scroller = p.root_scroller, a->title_widget = p.title_widget, a->large = p.large_title;
    a->adjustment = priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (p.root_scroller));
    break;
  }
  case APP_PHOTOS: {
    DemoPhotosParts p;

    demo_photos_get_parts (DEMO_PHOTOS (a->page), &p);
    a->scroller = p.scroller, a->adjustment = p.vadjustment, a->title_widget = p.title_widget, a->large = p.large_title;
    break;
  }
  case APP_CLOCK: {
    DemoClockParts p;

    demo_clock_get_parts (DEMO_CLOCK (a->page), &p);
    a->scroller = p.alarms_scroller, a->title_widget = p.title_widget, a->large = p.large_title;
    a->adjustment = priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (p.alarms_scroller));
    break;
  }
  }
}

/* A window short enough that every page has something to scroll. */
static void
app_init (App     *a,
          AppKind  kind,
          gboolean reduced)
{
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", TRUE,
                "gtk-interface-reduced-motion", reduced ? GTK_REDUCED_MOTION_REDUCE : GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
  a->window = priel_demo_window_new (NULL, 0, NULL);
  gtk_window_set_default_size (GTK_WINDOW (a->window), 360, 240);
  gtk_window_present (GTK_WINDOW (a->window));
  spin (500);
  a->page = priel_demo_window_open_app (a->window, app_ids[kind]);
  spin (900);
  app_parts (a, kind);
  g_assert_nonnull (a->large);
}

static void
app_done (App *a)
{
  gtk_window_destroy (GTK_WINDOW (a->window));
  g_object_set (gtk_settings_get_default (), "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_NO_PREFERENCE, NULL);
}

static void
app_scroll_to (App   *a,
               double value)
{
  gtk_adjustment_set_value (a->adjustment, value);
  spin (150);
}

static double
app_title_bottom (App *a)
{
  GtkWidget      *label = demo_large_title_get_label (a->large);
  graphene_rect_t bounds;

  g_assert_nonnull (label);
  g_assert_true (gtk_widget_compute_bounds (label, a->scroller, &bounds));

  return bounds.origin.y + bounds.size.height;
}

static void
test_app_follows_scroll (gconstpointer data)
{
  AppKind  kind = GPOINTER_TO_INT (data) >> 1;
  gboolean reduced = GPOINTER_TO_INT (data) & 1;
  App      a;
  double   bottom, fade = 16, range;

  app_init (&a, kind, reduced);
  app_scroll_to (&a, 0);
  g_assert_cmpfloat (demo_large_title_get_progress (a.large), ==, 0);
  g_assert_cmpfloat (gtk_widget_get_opacity (a.title_widget), ==, 0);
  bottom = app_title_bottom (&a);
  range = gtk_adjustment_get_upper (a.adjustment) - gtk_adjustment_get_page_size (a.adjustment);
  g_test_message ("bottom %f range %f", bottom, range);
  g_assert_cmpfloat (range, >, bottom + 40);

  app_scroll_to (&a, bottom - fade / 2);
  if (reduced)
    g_assert_cmpfloat (demo_large_title_get_progress (a.large), ==, 0);
  else
    g_assert_cmpfloat (fabs (demo_large_title_get_progress (a.large) - 0.5), <, 0.15);
  app_scroll_to (&a, bottom + 40);
  g_assert_cmpfloat (demo_large_title_get_progress (a.large), ==, 1);
  g_assert_cmpfloat (gtk_widget_get_opacity (a.title_widget), ==, 1);
  app_scroll_to (&a, bottom - fade / 2);
  if (reduced)
    g_assert_cmpfloat (demo_large_title_get_progress (a.large), ==, 0);
  else
    g_assert_cmpfloat (fabs (demo_large_title_get_progress (a.large) - 0.5), <, 0.15);
  app_scroll_to (&a, 0);
  g_assert_cmpfloat (demo_large_title_get_progress (a.large), ==, 0);
  app_done (&a);
}

static void
app_wait_idle (App *a)
{
  for (int i = 0; i < 300 && priel_scroll_view_get_motion (PRIEL_SCROLL_VIEW (a->scroller), GTK_ORIENTATION_VERTICAL) != PRIEL_SCROLL_MOTION_NONE; i++)
    spin (20);
}

static void
test_app_header_tap (gconstpointer data)
{
  AppKind kind = GPOINTER_TO_INT (data);
  App     a;
  double  range;

  app_init (&a, kind, FALSE);
  range = gtk_adjustment_get_upper (a.adjustment) - gtk_adjustment_get_page_size (a.adjustment);
  g_assert_cmpfloat (range, >, 60);
  app_scroll_to (&a, range);
  g_assert_cmpfloat (gtk_adjustment_get_value (a.adjustment), >, 60);
  demo_large_title_scroll_to_top (a.large);
  app_wait_idle (&a);
  g_assert_cmpfloat (gtk_adjustment_get_value (a.adjustment), ==, 0);
  app_done (&a);
}

/* Clock has four pages under a switcher and no large title: the bar title always shows, and the tap
 * takes the page that shows to its top. */
static void
test_clock_no_title_tap_follows_page (void)
{
  App            a;
  DemoClockParts p;
  GtkAdjustment *world;

  app_init (&a, APP_CLOCK, FALSE);
  g_assert_cmpfloat (demo_large_title_get_progress (a.large), ==, 1);
  g_assert_cmpfloat (gtk_widget_get_opacity (a.title_widget), ==, 1);
  demo_clock_get_parts (DEMO_CLOCK (a.page), &p);
  adw_view_stack_set_visible_child_name (p.stack, "world");
  spin (400);
  a.scroller = p.scrollers[1];
  world = priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (a.scroller));
  gtk_adjustment_set_value (world, gtk_adjustment_get_upper (world) - gtk_adjustment_get_page_size (world));
  spin (100);
  g_assert_cmpfloat (gtk_adjustment_get_value (world), >, 0);
  demo_large_title_scroll_to_top (a.large);
  a.adjustment = world;
  app_wait_idle (&a);
  g_assert_cmpfloat (gtk_adjustment_get_value (world), ==, 0);
  app_done (&a);
}

int
main (int   argc,
      char *argv[])
{
  gtk_test_init (&argc, &argv, NULL);
  adw_init ();
  g_test_add_data_func ("/demo/large-title/follows-scroll", GINT_TO_POINTER (FALSE), test_title_follows_scroll);
  g_test_add_data_func ("/demo/large-title/follows-scroll-reduced", GINT_TO_POINTER (TRUE), test_title_follows_scroll);
  g_test_add_data_func ("/demo/large-title/header-tap", GINT_TO_POINTER (FALSE), test_header_tap);
  g_test_add_data_func ("/demo/large-title/header-tap-fling", GINT_TO_POINTER (TRUE), test_header_tap);
  g_test_add_func ("/demo/large-title/header-tap-reduced", test_header_tap_reduced);
  g_test_add_func ("/demo/large-title/home-key", test_home_key);
  for (int kind = APP_MESSAGES; kind <= APP_PHOTOS; kind++) {
    g_autofree char *path = g_strdup_printf ("/demo/large-title/%s/follows-scroll", app_ids[kind]);
    g_autofree char *reduced = g_strdup_printf ("/demo/large-title/%s/follows-scroll-reduced", app_ids[kind]);
    g_autofree char *tap = g_strdup_printf ("/demo/large-title/%s/header-tap", app_ids[kind]);

    g_test_add_data_func (path, GINT_TO_POINTER (kind << 1), test_app_follows_scroll);
    g_test_add_data_func (reduced, GINT_TO_POINTER ((kind << 1) | 1), test_app_follows_scroll);
    g_test_add_data_func (tap, GINT_TO_POINTER (kind), test_app_header_tap);
  }
  g_test_add_func ("/demo/large-title/clock/no-title-tap-follows-page", test_clock_no_title_tap_follows_page);
  g_test_add_func ("/demo/index-strip/maps-and-jumps", test_strip_maps_and_jumps);
  g_test_add_data_func ("/demo/index-strip/side-ltr", GINT_TO_POINTER (FALSE), test_strip_side);
  g_test_add_data_func ("/demo/index-strip/side-rtl", GINT_TO_POINTER (TRUE), test_strip_side);

  return g_test_run ();
}
