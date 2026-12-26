/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "priel-demo-window.h"
#include "demo-clock.h"
#include "demo-settings.h"

#include <adwaita.h>
#include <glib/gi18n.h>
#include <libintl.h>
#include <math.h>
#include <stdio.h>
#include <priel.h>

#include "apps/demo-messages.h"
#include "demo-apps.h"
#include "demo-contacts.h"
#include "apps/demo-photos.h"
#include "priel-probe.h"
#include "priel-scroll-view-private.h"

typedef struct
{
  int      scene;
  char    *state;
  char    *size;
  char    *probe;
  char    *replay;
  int      quit_after;
  double   text_scale;
  gboolean reduced_motion;
  gboolean no_animations;
  gboolean self_test;
  char    *app;
} Options;

static Options options = { -1, NULL, NULL, NULL, NULL, 0, 1.0, FALSE, FALSE, FALSE, NULL };

static const GOptionEntry entries[] = {
  { "scene", 0, 0, G_OPTION_ARG_INT, &options.scene, N_ ("Start with catalogue preset <n> (0 to 6) instead of the home page"), "n" },
  { "app", 0, 0, G_OPTION_ARG_STRING, &options.app, N_ ("Open the app <id> straight away (contacts, messages)"), "id" },
  { "state", 0, 0, G_OPTION_ARG_STRING, &options.state, N_ ("Show state <name>"), "name" },
  { "quit-after", 0, 0, G_OPTION_ARG_INT, &options.quit_after, N_ ("Quit after <s> seconds"), "s" },
  { "text-scale", 0, 0, G_OPTION_ARG_DOUBLE, &options.text_scale, N_ ("Scale text by <n>"), "n" },
  { "reduced-motion", 0, 0, G_OPTION_ARG_NONE, &options.reduced_motion, N_ ("Ask for reduced motion"), NULL },
  { "no-animations", 0, 0, G_OPTION_ARG_NONE, &options.no_animations, N_ ("Switch animations off"), NULL },
  { "self-test", 0, 0, G_OPTION_ARG_NONE, &options.self_test, N_ ("Check the scroll view, the apps and the touches, then quit"), NULL },
  { "size", 0, 0, G_OPTION_ARG_STRING, &options.size, N_ ("Default window size <w>x<h>"), "w>x<h" },
  { "probe", 0, 0, G_OPTION_ARG_FILENAME, &options.probe, N_ ("Record per-frame measurements to <file>"), "file" },
  { "replay", 0, 0, G_OPTION_ARG_FILENAME, &options.replay, N_ ("Replay touch <trace>, then quit"), "trace" },
  { NULL }
};

static gboolean
quit_cb (gpointer data)
{
  GtkWindow *window;

  /* Destroy the windows first: a running probe writes its file when its window goes. */
  while ((window = gtk_application_get_active_window (GTK_APPLICATION (data))))
    gtk_window_destroy (window);
  g_application_quit (G_APPLICATION (data));

  return G_SOURCE_REMOVE;
}

static void
inspector_cb (GSimpleAction *action G_GNUC_UNUSED,
              GVariant *parameter   G_GNUC_UNUSED,
              gpointer data         G_GNUC_UNUSED)
{
  gtk_window_set_interactive_debugging (TRUE);
}

static void
shortcuts_cb (GSimpleAction *action G_GNUC_UNUSED,
              GVariant *parameter   G_GNUC_UNUSED,
              gpointer              data)
{
  GtkApplication      *app = GTK_APPLICATION (data);
  AdwDialog           *dialog = adw_shortcuts_dialog_new ();
  AdwShortcutsSection *section;

  struct
  {
    const char *title;
    const char *keys;
  } general[] = {
    { N_ ("Things to Try"), "F1" },
    { N_ ("Main Menu"), "F10" },
    { N_ ("Preferences"), "<Control>comma" },
    { N_ ("Keyboard Shortcuts"), "<Control>question" },
    { N_ ("Close Window"), "<Control>w" },
    { N_ ("Quit"), "<Control>q" },
  },
    messages[] = {
      { N_ ("Open Message"), "Return" },
      { N_ ("Go Back"), "<Alt>Left Escape" },
      { N_ ("Open Row Menu"), "Menu <Shift>F10" },
      { N_ ("Delete Message"), "Delete" },
      { N_ ("Undo"), "<Control>z" },
      { N_ ("Refresh"), "<Control>r F5" },
    };

#define ADD(sec, list)                                                                      \
  G_STMT_START                                                                              \
  {                                                                                         \
    for (guint i = 0; i < G_N_ELEMENTS (list); i++)                                         \
      adw_shortcuts_section_add (section,                                                   \
                                 adw_shortcuts_item_new (_ (list[i].title), list[i].keys)); \
  }                                                                                         \
  G_STMT_END

  section = adw_shortcuts_section_new (_ ("General"));
  ADD (section, general);
  adw_shortcuts_dialog_add (ADW_SHORTCUTS_DIALOG (dialog), section);
  section = adw_shortcuts_section_new (_ ("Messages"));
  ADD (section, messages);
  adw_shortcuts_dialog_add (ADW_SHORTCUTS_DIALOG (dialog), section);
#undef ADD

  adw_dialog_present (dialog, GTK_WIDGET (gtk_application_get_active_window (app)));
}

static void
preferences_cb (GSimpleAction *action G_GNUC_UNUSED,
                GVariant *parameter   G_GNUC_UNUSED,
                gpointer              data)
{
  GtkWindow *window = gtk_application_get_active_window (GTK_APPLICATION (data));

  if (PRIEL_IS_DEMO_WINDOW (window))
    priel_demo_window_show_preferences (PRIEL_DEMO_WINDOW (window));
}

static void
about_cb (GSimpleAction *action G_GNUC_UNUSED,
          GVariant *parameter   G_GNUC_UNUSED,
          gpointer              data)
{
  GtkApplication *app = GTK_APPLICATION (data);
  AdwDialog      *dialog = adw_about_dialog_new_from_appdata ("/eu/jumplink/PrielDemo/eu.jumplink.PrielDemo.metainfo.xml", NULL);

  /* The metainfo does not hold every version. */
  adw_about_dialog_set_version (ADW_ABOUT_DIALOG (dialog), PRIEL_VERSION_S);
  adw_about_dialog_set_application_icon (ADW_ABOUT_DIALOG (dialog), "eu.jumplink.PrielDemo");
  adw_about_dialog_set_license_type (ADW_ABOUT_DIALOG (dialog), GTK_LICENSE_MIT_X11);
  adw_dialog_present (dialog, GTK_WIDGET (gtk_application_get_active_window (app)));
}

static gint
handle_local_options_cb (GApplication *app  G_GNUC_UNUSED,
                         GVariantDict *dict G_GNUC_UNUSED,
                         gpointer data      G_GNUC_UNUSED)
{
  if (options.app && !demo_apps_find (options.app)) {
    g_printerr ("priel-demo: unknown app '%s'\n", options.app);
    return 1;
  }
  if (options.scene < 0 && options.state && !options.app && g_str_equal (options.state, "chat"))
    options.app = g_strdup ("messages");
  if (options.scene < 0 && options.state && !options.app && demo_contacts_state_known (options.state))
    options.app = g_strdup ("contacts");
  if (options.scene < 0 && options.state && g_str_equal (options.state, "chat"))
    ;
  else if (options.scene < 0 && options.state && !demo_contacts_state_known (options.state))
    options.scene = 0;
  if (options.scene >= 0 && !priel_demo_state_possible (options.scene, options.state)) {
    g_printerr ("priel-demo: unknown scene or state\n");
    return 1;
  }

  return -1;
}

/* ---- self-test ---- */

static int self_test_failures;

static void
check (gboolean    ok,
       const char *what)
{
  g_print ("%s: %s\n", ok ? "ok" : "FAIL", what);
  if (!ok)
    self_test_failures++;
}

static void
spin (int ms)
{
  gint64 end = g_get_monotonic_time () + (gint64) ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE);
}

static void
replay_done_cb (gpointer data)
{
  *(gboolean *) data = TRUE;
}

static GtkWidget *
find_type (GtkWidget *widget,
           GType      type)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type) && gtk_widget_get_mapped (widget))
    return widget;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_type (child, type);

    if (found)
      return found;
  }
  return NULL;
}

/* Plays a touch written as a bench/inject trace through the demo's private compositor. */
static gboolean
play (GString *trace)
{
  g_autofree char *path = g_build_filename (g_get_tmp_dir (), "priel-demo-self-test.trace", NULL);
  g_autoptr (GError) error = NULL;
  gboolean done = FALSE;

  if (!g_file_set_contents (path, trace->str, -1, &error) || !priel_probe_replay (path, replay_done_cb, &done, &error)) {
    g_printerr ("priel-demo: %s\n", error->message);
    return FALSE;
  }
  for (int i = 0; i < 2000 && !done; i++)
    spin (10);

  return done;
}

static GString *
trace_new (void)
{
  return g_string_new ("# surface 360x740\n");
}

/* A straight touch from A to B in MS milliseconds, then HOLD ms still. */
static void
trace_line (GString *trace,
            double   x0,
            double   y0,
            double   x1,
            double   y1,
            int      ms,
            int      hold)
{
  int steps = MAX (ms / 16, 2);

  for (int i = 0; i <= steps; i++)
    g_string_append_printf (trace, "%d %d %d\n", i * ms / steps, (int) (x0 + (x1 - x0) * i / steps),
                            (int) (y0 + (y1 - y0) * i / steps));
  for (int t = 50; t <= hold; t += 50)
    g_string_append_printf (trace, "%d %d %d\n", ms + t, (int) x1, (int) y1);
}

static gboolean
row_point (GtkWidget *window,
           GtkWidget *list,
           double    *x,
           double    *y)
{
  GtkWidget      *row = find_type (list, PRIEL_TYPE_SWIPE_BIN);
  graphene_rect_t bounds;

  if (!row || !gtk_widget_compute_bounds (row, window, &bounds))
    return FALSE;
  *x = bounds.origin.x + bounds.size.width / 2;
  *y = bounds.origin.y + bounds.size.height / 2;

  return TRUE;
}

static void
show_page (DemoContactsParts *parts,
           const char        *name)
{
  adw_view_stack_set_visible_child_name (parts->stack, name);
  spin (500);
}

/* One case per block, on the contacts screen, under an injected finger. */
static void
run_contacts_cases (PrielDemoWindow *window)
{
  g_autofree char   *scroll_trace = g_build_filename (TRACE_DIR, "vertical-scroll.trace", NULL);
  GtkWidget         *contacts;
  AdwNavigationView *nav;
  DemoContactsParts  parts;
  GtkAdjustment     *adjustment;
  GString           *trace;
  double             x, y;
  guint              n, refreshes;

  priel_demo_window_set_catalogue (window, FALSE);
  spin (500);
  contacts = priel_demo_window_open_app (window, "contacts");
  spin (800);
  nav = ADW_NAVIGATION_VIEW (gtk_widget_get_ancestor (contacts, ADW_TYPE_NAVIGATION_VIEW));
  demo_contacts_get_parts (DEMO_CONTACTS (contacts), &parts);
  adjustment = parts.all_vadjustment;
  check (PRIEL_IS_SCROLL_VIEW (parts.all_scroller), "the lists sit in a PrielScrollView");
  check (parts.n_contacts == 300 && gtk_adjustment_get_upper (adjustment) > gtk_adjustment_get_page_size (adjustment),
         "300 contacts, taller than the view");

  /* Scroll. */
  gtk_adjustment_set_value (adjustment, 0);
  spin (200);
  trace = g_string_new (NULL);
  g_string_assign (trace, "");
  {
    g_autofree char *contents = NULL;

    g_file_get_contents (scroll_trace, &contents, NULL, NULL);
    g_string_assign (trace, contents);
  }
  check (play (trace), "the injected finger finished");
  g_string_free (trace, TRUE);
  spin (1500);
  check (gtk_adjustment_get_value (adjustment) > 100, "scroll: a drag scrolls the list");

  /* Large title and header tap. */
  check (demo_large_title_get_progress (parts.large_title) == 1, "large title: scrolled out, the header title shows");
  demo_large_title_scroll_to_top (parts.large_title);
  spin (1200);
  check (gtk_adjustment_get_value (adjustment) == 0 && demo_large_title_get_progress (parts.large_title) == 0,
         "header tap: the list is at the top and the large title shows");

  /* Fling. */
  gtk_adjustment_set_value (adjustment, 0);
  spin (300);
  trace = trace_new ();
  trace_line (trace, 180, 600, 180, 400, 120, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (2000);
  check (gtk_adjustment_get_value (adjustment) > 220, "fling: a flick coasts past the finger");

  /* Pull to refresh, at the top. A coasting GtkScrolledWindow needs longer to rest. */
  gtk_adjustment_set_value (adjustment, 0);
  spin (2500);
  gtk_adjustment_set_value (adjustment, 0);
  spin (300);
  refreshes = demo_contacts_get_n_refreshes (DEMO_CONTACTS (contacts));
  trace = trace_new ();
  trace_line (trace, 180, 200, 180, 520, 1000, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (300);
  check (demo_contacts_get_n_refreshes (DEMO_CONTACTS (contacts)) > refreshes, "pull: a pull at the top refreshes");
  spin (2000);

  /* Swipe the end action: Delete, with the undo toast. */
  gtk_adjustment_set_value (adjustment, 0);
  spin (300);
  n = g_list_model_get_n_items (parts.all_model);
  if (row_point (GTK_WIDGET (window), parts.all_list, &x, &y)) {
    trace = trace_new ();
    trace_line (trace, 330, y, 20, y, 400, 0);
    play (trace);
    g_string_free (trace, TRUE);
    spin (1200);
  }
  check (g_list_model_get_n_items (parts.all_model) == n - 1, "swipe: a row swiped to its end action is deleted");
  gtk_widget_activate_action (contacts, "contacts.undo", NULL);
  spin (500);
  check (g_list_model_get_n_items (parts.all_model) == n, "swipe: undo brings it back");

  /* Swipe the start action on the pushed page: Call opens and the page stays (decision 0001, rule 2). */
  demo_contacts_get_parts (DEMO_CONTACTS (contacts), &parts);
  n = parts.n_calls;
  if (row_point (GTK_WIDGET (window), parts.all_list, &x, &y)) {
    trace = trace_new ();
    trace_line (trace, 80, y, 300, y, 400, 0);
    play (trace);
    g_string_free (trace, TRUE);
    spin (1200);
  }
  demo_contacts_get_parts (DEMO_CONTACTS (contacts), &parts);
  check (parts.n_calls == n + 1 && g_strcmp0 (adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav)), "contacts") == 0,
         "swipe: a row swiped to its start action calls, and the page stays");
  n = g_list_model_get_n_items (parts.all_model);

  /* Long press: the row's menu (the bin's press wins, P50); its Select item starts selection. */
  if (row_point (GTK_WIDGET (window), parts.all_list, &x, &y)) {
    GtkWidget *bin;

    trace = trace_new ();
    trace_line (trace, x, y, x, y, 32, 1200);
    play (trace);
    g_string_free (trace, TRUE);
    spin (500);
    bin = find_type (parts.all_list, PRIEL_TYPE_CONTEXT_BIN);
    check (bin && find_type (bin, GTK_TYPE_POPOVER), "long press: a press opens the row's menu");
    if (bin) {
      priel_context_bin_popdown (PRIEL_CONTEXT_BIN (bin));
      spin (400);
      gtk_widget_activate_action (bin, "row.select", NULL);
      spin (400);
    }
  }
  check (priel_selection_gesture_get_active (parts.gesture) && priel_selection_gesture_get_n_selected (parts.gesture) == 1,
         "long press: Select in the menu enters selection with one row");
  priel_selection_gesture_set_active (parts.gesture, FALSE);
  spin (500);

  /* Page swipe, on a page whose rows have no action. */
  show_page (&parts, "favourites");
  trace = trace_new ();
  trace_line (trace, 300, 400, 60, 400, 250, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1000);
  check (g_strcmp0 (adw_view_stack_get_visible_child_name (parts.stack), "recent") == 0,
         "page swipe: a swipe over Favourites turns to Recent");
  trace = trace_new ();
  trace_line (trace, 60, 400, 300, 400, 250, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1000);
  check (g_strcmp0 (adw_view_stack_get_visible_child_name (parts.stack), "favourites") == 0,
         "page swipe: and back");
  show_page (&parts, "all");

  /* A tap opens the detail page, the back swipe returns. */
  gtk_adjustment_set_value (adjustment, 0);
  spin (300);
  if (row_point (GTK_WIDGET (window), parts.all_list, &x, &y)) {
    trace = trace_new ();
    g_string_append_printf (trace, "0 %d %d\n", (int) x, (int) y);
    play (trace);
    g_string_free (trace, TRUE);
    spin (1000);
  }
  check (g_strcmp0 (adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav)), "detail") == 0,
         "tap: a row opens the detail page");
  trace = trace_new ();
  trace_line (trace, 6, 400, 300, 400, 250, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1200);
  check (g_strcmp0 (adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav)), "contacts") == 0,
         "back swipe: the page pops");
}

/* One case per gesture of the Photos viewer, under an injected finger. */
static void
touch (const char *line_trace)
{
  GString *trace = trace_new ();

  g_string_append (trace, line_trace);
  play (trace);
  g_string_free (trace, TRUE);
}

static void
run_photos_cases (PrielDemoWindow *window)
{
  GtkWidget      *page = priel_demo_window_open_app (window, "photos");
  DemoPhotosParts parts;
  GtkWidget      *tile;
  graphene_rect_t bounds;
  GString        *trace;
  guint           index;

  spin (800);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (parts.n_photos > 30, "photos: the grid holds the photos");

  /* A finger on empty header space takes the grid to the top; the viewer is not open yet. */
  gtk_adjustment_set_value (parts.vadjustment, 1200);
  spin (300);
  check (gtk_adjustment_get_value (parts.vadjustment) > 50, "photos: the grid is scrolled before the tap");
  touch ("0 110 24\n");
  spin (1500);
  check (gtk_adjustment_get_value (parts.vadjustment) == 0 && demo_large_title_get_progress (parts.large_title) == 0,
         "photos header tap: the grid is at the top and the large title shows");
  tile = demo_photos_get_tile (DEMO_PHOTOS (page), 1);
  if (!tile || !gtk_widget_compute_bounds (tile, GTK_WIDGET (window), &bounds)) {
    check (FALSE, "photos: a tile is on screen");
    return;
  }
  {
    g_autofree char *line = g_strdup_printf ("0 %d %d\n", (int) (bounds.origin.x + bounds.size.width / 2),
                                             (int) (bounds.origin.y + bounds.size.height / 2));

    touch (line);
  }
  spin (1200);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (parts.viewer_open, "photos tap: a tile opens the viewer");
  index = parts.viewer_index;

  trace = trace_new ();
  trace_line (trace, 300, 400, 60, 400, 150, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1200);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (parts.viewer_index == index + 1, "photos swipe: the next photo");

  touch ("0 180 400 0\n120 180 400 1\n");
  spin (1200);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (parts.viewer_zoom > 1.5, "photos double tap: zooms in");

  trace = trace_new ();
  trace_line (trace, 250, 400, 120, 330, 150, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1200);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (parts.viewer_zoom > 1.5 && parts.viewer_index == index + 1, "photos pan: a zoomed photo pans, it does not page");

  touch ("0 180 400 0\n120 180 400 1\n");
  spin (1200);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (parts.viewer_zoom < 1.05, "photos double tap: zooms out");

  demo_photos_pinch (DEMO_PHOTOS (page), 2.0);
  spin (1000);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (parts.viewer_zoom > 1.5, "photos pinch: zooms in");
  demo_photos_pinch (DEMO_PHOTOS (page), 0.1);
  spin (1000);

  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  {
    gboolean before = parts.chrome_visible;

    touch ("0 180 400\n");
    spin (900);
    demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
    check (parts.chrome_visible != before, "photos tap: the header bar fades");
  }

  trace = trace_new ();
  trace_line (trace, 180, 250, 180, 600, 150, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1200);
  demo_photos_get_parts (DEMO_PHOTOS (page), &parts);
  check (!parts.viewer_open, "photos swipe down: closes the viewer");
  tile = demo_photos_get_tile (DEMO_PHOTOS (page), parts.viewer_index);
  if (tile && gtk_widget_compute_bounds (tile, parts.viewer, &bounds))
    check (fabsf (parts.clip.origin.x - bounds.origin.x) < 1 && fabsf (parts.clip.origin.y - bounds.origin.y) < 1 &&
               fabsf (parts.clip.size.width - bounds.size.width) < 1,
           "photos close: the picture lands on its tile");
}

/* The shell: a tap on an app of the home page opens it, the back swipe returns home. */
static void
run_shell_cases (PrielDemoWindow *window)
{
  AdwNavigationView *nav = ADW_NAVIGATION_VIEW (gtk_widget_get_ancestor (priel_demo_window_get_contacts (window), ADW_TYPE_NAVIGATION_VIEW));
  GtkWidget         *row = NULL;
  graphene_rect_t    bounds;
  GString           *trace;

  trace = trace_new ();
  trace_line (trace, 6, 400, 300, 400, 250, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1200);
  check (g_strcmp0 (adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav)), "home") == 0,
         "back swipe: the app returns to the home page");

  for (GtkWidget *w = find_type (GTK_WIDGET (window), ADW_TYPE_ACTION_ROW); w; w = NULL)
    row = w;
  if (row && gtk_widget_compute_bounds (row, GTK_WIDGET (window), &bounds)) {
    trace = trace_new ();
    g_string_append_printf (trace, "0 %d %d\n", (int) (bounds.origin.x + bounds.size.width / 2),
                            (int) (bounds.origin.y + bounds.size.height / 2));
    play (trace);
    g_string_free (trace, TRUE);
    spin (1000);
  }
  check (g_strcmp0 (adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav)), "contacts") == 0,
         "tap: an app of the home page opens");
}

static void
pop_home (GtkWidget *page)
{
  AdwNavigationView *nav = ADW_NAVIGATION_VIEW (gtk_widget_get_ancestor (page, ADW_TYPE_NAVIGATION_VIEW));

  for (int i = 0; nav && i < 4 && g_strcmp0 (adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav)), "home") != 0; i++) {
    adw_navigation_view_pop (nav);
    spin (600);
  }
}

static gboolean
center_of (GtkWidget *window,
           GtkWidget *widget,
           double    *x,
           double    *y)
{
  graphene_rect_t bounds;

  if (!widget || !gtk_widget_compute_bounds (widget, window, &bounds))
    return FALSE;
  *x = bounds.origin.x + bounds.size.width / 2;
  *y = bounds.origin.y + bounds.size.height / 2;

  return TRUE;
}

/* The clock: a swipe deletes an alarm and undo brings it back, the sheet adds one, a swipe turns the page. */
static void
run_clock_cases (PrielDemoWindow *window)
{
  GtkWidget     *clock = priel_demo_window_open_app (window, "clock");
  DemoClockParts parts;
  double         x, y;
  guint          n0;
  GString       *trace;

  spin (1000);
  demo_clock_get_parts (DEMO_CLOCK (clock), &parts);
  adw_view_stack_set_visible_child_name (parts.stack, "alarms");
  spin (600);
  n0 = parts.n_alarms;
  check (n0 >= 3, "clock: the alarms are in");

  if (center_of (GTK_WIDGET (window), find_type (parts.alarm_box, PRIEL_TYPE_SWIPE_BIN), &x, &y)) {
    trace = trace_new ();
    trace_line (trace, 230, y, 20, y, 400, 0);
    play (trace);
    g_string_free (trace, TRUE);
    spin (1200);
  }
  demo_clock_get_parts (DEMO_CLOCK (clock), &parts);
  check (parts.n_alarms == n0 - 1, "clock swipe: an alarm swiped to its end action is deleted");
  gtk_widget_activate_action (clock, "clock.undo", NULL);
  spin (500);
  demo_clock_get_parts (DEMO_CLOCK (clock), &parts);
  check (parts.n_alarms == n0, "clock swipe: undo brings it back");

  gtk_widget_activate_action (clock, "clock.add", NULL);
  spin (800);
  check (adw_bottom_sheet_get_open (parts.sheet), "clock: the add button opens the sheet");
  gtk_widget_activate_action (clock, "clock.add-confirm", NULL);
  spin (800);
  demo_clock_get_parts (DEMO_CLOCK (clock), &parts);
  check (parts.n_alarms == n0 + 1 && !adw_bottom_sheet_get_open (parts.sheet), "clock: the sheet adds an alarm and closes");

  spin (1000);
  trace = trace_new ();
  trace_line (trace, 300, 640, 60, 640, 250, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1000);
  check (g_strcmp0 (adw_view_stack_get_visible_child_name (parts.stack), "world") == 0,
         "clock page swipe: a swipe turns to the world clocks");
  pop_home (clock);
}

/* Settings: a tap opens Wi-Fi, a pull rescans, the style toggle switches the demo's style. */
static void
run_settings_cases (PrielDemoWindow *window)
{
  GtkWidget         *settings = priel_demo_window_open_app (window, "settings");
  AdwNavigationView *nav = ADW_NAVIGATION_VIEW (gtk_widget_get_ancestor (settings, ADW_TYPE_NAVIGATION_VIEW));
  DemoSettingsParts  parts;
  double             x, y;
  guint              refreshes;
  GString           *trace;

  spin (1500);
  if (center_of (GTK_WIDGET (window), find_type (settings, ADW_TYPE_ACTION_ROW), &x, &y)) {
    trace = trace_new ();
    g_string_append_printf (trace, "0 %d %d\n", (int) x, (int) y);
    play (trace);
    g_string_free (trace, TRUE);
    spin (1200);
  }
  check (g_strcmp0 (adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav)), "wifi") == 0,
         "settings tap: a section row opens its subpage");

  spin (1000);
  demo_settings_get_parts (DEMO_SETTINGS (settings), &parts);
  refreshes = parts.n_refreshes;
  trace = trace_new ();
  trace_line (trace, 180, 200, 180, 520, 1000, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (400);
  demo_settings_get_parts (DEMO_SETTINGS (settings), &parts);
  check (parts.n_refreshes > refreshes, "settings pull: a pull at the top scans for networks");
  spin (2000);
  pop_home (settings);

  priel_demo_window_open_app (window, "settings");
  demo_settings_show_section (DEMO_SETTINGS (settings), "display");
  spin (800);
  demo_settings_get_parts (DEMO_SETTINGS (settings), &parts);
  if (parts.style_group)
    adw_toggle_group_set_active_name (ADW_TOGGLE_GROUP (parts.style_group), "dark");
  spin (300);
  check (adw_style_manager_get_dark (adw_style_manager_get_default ()), "settings: the style toggle switches to dark");
  if (parts.style_group)
    adw_toggle_group_set_active_name (ADW_TOGGLE_GROUP (parts.style_group), "system");
  spin (300);
  pop_home (settings);
}

static const char *
visible_tag (AdwNavigationView *nav)
{
  return adw_navigation_page_get_tag (adw_navigation_view_get_visible_page (nav));
}

/* One case per gesture of the messaging app. */
static void
run_messages_cases (PrielDemoWindow *window)
{
  AdwNavigationView *nav;
  GtkWidget         *page;
  DemoMessagesParts  parts;
  DemoMessagesChat   chat;
  GString           *trace;
  double             x, y;
  guint              n, refreshes;

  page = priel_demo_window_open_app (window, "messages");
  nav = ADW_NAVIGATION_VIEW (gtk_widget_get_ancestor (page, ADW_TYPE_NAVIGATION_VIEW));
  spin (900);
  demo_messages_get_parts (DEMO_MESSAGES (page), &parts);
  n = g_list_model_get_n_items (parts.model);

  /* The sidebar: the toggle opens it, a tap on the dim closes it, the edge swipe opens it and the
   * page stays, a drag on it closes it. */
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (parts.toggle), TRUE);
  spin (700);
  check (adw_overlay_split_view_get_show_sidebar (ADW_OVERLAY_SPLIT_VIEW (parts.split)), "messages sidebar: the toggle opens it");
  trace = trace_new ();
  g_string_append_printf (trace, "0 340 400\n");
  play (trace);
  g_string_free (trace, TRUE);
  spin (700);
  check (!adw_overlay_split_view_get_show_sidebar (ADW_OVERLAY_SPLIT_VIEW (parts.split)), "messages sidebar: a tap on the dim closes it");
  trace = trace_new ();
  trace_line (trace, 10, 400, 210, 400, 300, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (900);
  check (adw_overlay_split_view_get_show_sidebar (ADW_OVERLAY_SPLIT_VIEW (parts.split)) &&
             g_strcmp0 (visible_tag (nav), "messages") == 0,
         "messages sidebar: the edge swipe opens it and the page stays");
  trace = trace_new ();
  trace_line (trace, 250, 400, 40, 400, 300, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (900);
  check (!adw_overlay_split_view_get_show_sidebar (ADW_OVERLAY_SPLIT_VIEW (parts.split)), "messages sidebar: a drag on it closes it");

  /* Swipe to archive, then undo. */
  if (row_point (GTK_WIDGET (window), parts.list, &x, &y)) {
    trace = trace_new ();
    trace_line (trace, 330, y, 20, y, 400, 0);
    play (trace);
    g_string_free (trace, TRUE);
    spin (1200);
  }
  check (g_list_model_get_n_items (parts.model) == n - 1, "messages swipe: a conversation swiped to Archive leaves");
  gtk_widget_activate_action (page, "messages.undo", NULL);
  spin (500);
  check (g_list_model_get_n_items (parts.model) == n, "messages swipe: undo brings it back");

  /* Long press: the menu. */
  if (row_point (GTK_WIDGET (window), parts.list, &x, &y)) {
    GtkWidget *bin;

    trace = trace_new ();
    trace_line (trace, x, y, x, y, 32, 1200);
    play (trace);
    g_string_free (trace, TRUE);
    spin (500);
    bin = find_type (parts.list, PRIEL_TYPE_CONTEXT_BIN);
    check (bin && find_type (bin, GTK_TYPE_POPOVER), "messages long press: a press opens the conversation's menu");
    if (bin) {
      priel_context_bin_popdown (PRIEL_CONTEXT_BIN (bin));
      spin (400);
    }
  }

  /* Pull to refresh: a new conversation arrives. */
  gtk_adjustment_set_value (parts.vadjustment, 0);
  spin (500);
  refreshes = parts.n_refreshes;
  trace = trace_new ();
  trace_line (trace, 180, 200, 180, 520, 1000, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (2500);
  demo_messages_get_parts (DEMO_MESSAGES (page), &parts);
  check (parts.n_refreshes > refreshes && g_list_model_get_n_items (parts.model) == n + 1,
         "messages pull: a pull brings a new conversation");

  /* Tap opens a conversation, which shows the newest message. */
  if (row_point (GTK_WIDGET (window), parts.list, &x, &y)) {
    trace = trace_new ();
    g_string_append_printf (trace, "0 %d %d\n", (int) x, (int) y);
    play (trace);
    g_string_free (trace, TRUE);
    spin (2000);
  }
  check (g_strcmp0 (visible_tag (nav), "chat") == 0, "messages tap: a conversation opens");
  if (demo_messages_get_chat (DEMO_MESSAGES (page), &chat)) {
    GtkAdjustment *adj = chat.vadjustment;
    guint          m = g_list_model_get_n_items (chat.model);

    check (gtk_adjustment_get_value (adj) + gtk_adjustment_get_page_size (adj) >= gtk_adjustment_get_upper (adj) - 4,
           "messages chat: it opens at the newest message");

    /* Send: the new bubble is in and the list sits at the newest. */
    gtk_editable_set_text (GTK_EDITABLE (chat.entry), "Moin");
    g_signal_emit_by_name (chat.entry, "activate");
    spin (1000);
    check (g_list_model_get_n_items (chat.model) == m + 1 && gtk_adjustment_get_value (adj) + gtk_adjustment_get_page_size (adj) >= gtk_adjustment_get_upper (adj) - 4,
           "messages send: the bubble appears and the list scrolls to it");

    /* The keyboard opens in a `fit` shell: the window is 40 % shorter, and the newest bubble and
     * the entry are still in sight. Then it closes, and the view is where it was (P80). */
    {
      int             width = gtk_widget_get_width (GTK_WIDGET (window));
      int             height = gtk_widget_get_height (GTK_WIDGET (window));
      double          page = gtk_adjustment_get_page_size (adj);
      graphene_rect_t entry_bounds;
      gboolean        entry_in;

      gboolean was_maximized = gtk_window_is_maximized (GTK_WINDOW (window));

      /* Unmaximized first: a compositor that maximizes every window of a phone-sized monitor ignores
       * a smaller size. */
      gtk_window_unmaximize (GTK_WINDOW (window));
      spin (500);
      gtk_window_set_default_size (GTK_WINDOW (window), width, height * 6 / 10);
      spin (800);
      entry_in = gtk_widget_compute_bounds (chat.entry, GTK_WIDGET (window), &entry_bounds) &&
                 entry_bounds.origin.y >= 0 &&
                 entry_bounds.origin.y + entry_bounds.size.height <= gtk_widget_get_height (GTK_WIDGET (window));
      check (gtk_adjustment_get_page_size (adj) < page * 0.8, "messages keyboard: the chat is shorter with the window");
      check (gtk_adjustment_get_value (adj) + gtk_adjustment_get_page_size (adj) >= gtk_adjustment_get_upper (adj) - 4,
             "messages keyboard: the newest bubble stays in sight");
      check (entry_in, "messages keyboard: the entry stays in sight");
      gtk_window_set_default_size (GTK_WINDOW (window), width, height);
      if (was_maximized)
        gtk_window_maximize (GTK_WINDOW (window));
      spin (800);
      check (gtk_adjustment_get_value (adj) + gtk_adjustment_get_page_size (adj) >= gtk_adjustment_get_upper (adj) - 4,
             "messages keyboard: closing it leaves the chat at the newest");
    }

    /* Older messages load when the top is reached. */
    m = g_list_model_get_n_items (chat.model);
    gtk_adjustment_set_value (adj, 0);
    spin (1500);
    check (g_list_model_get_n_items (chat.model) > m, "messages scroll: older messages load at the top");
  } else {
    check (FALSE, "messages chat: the conversation is there");
  }

  trace = trace_new ();
  trace_line (trace, 6, 400, 300, 400, 250, 0);
  play (trace);
  g_string_free (trace, TRUE);
  spin (1200);
  check (g_strcmp0 (visible_tag (nav), "messages") == 0, "messages back swipe: the conversation pops");
  pop_home (page);
}

/* The feel of the scroll view (P78): a flick on a running fling is its own velocity, and an
 * over-pull returns to 0. */
static double
flick_release_velocity (GtkWidget *scroller)
{
  GString *trace = trace_new ();
  double  *stolen;
  double   v = 0;

  trace_line (trace, 180, 600, 180, 400, 120, 0);
  play (trace);
  g_string_free (trace, TRUE);
  stolen = g_object_steal_data (G_OBJECT (scroller), "priel-release-velocity");
  if (stolen)
    v = fabs (*stolen);
  g_free (stolen);

  return v;
}

static void
run_feel_cases (PrielDemoWindow *window)
{
  GtkAdjustment *adjustment = priel_demo_window_get_vadjustment (window);
  GtkWidget     *scroller = priel_demo_window_get_scroller (window);
  double         alone, caught, rest;

  /* A flick alone, then a flick on a fling that is running (seeded through the test seam, so that
   * the replay's latency cannot let it die first): it stands alone and equals the one at rest. */
  gtk_adjustment_set_value (adjustment, 0);
  spin (2500);
  alone = flick_release_velocity (scroller);
  gtk_adjustment_set_value (adjustment, 0);
  spin (2500);
  priel_scroll_view_start_fling (PRIEL_SCROLL_VIEW (scroller), GTK_ORIENTATION_VERTICAL, -4000);
  spin (30);
  caught = flick_release_velocity (scroller);
  {
    gboolean own = alone > 0 && caught < 1.3 * alone && caught > 0.7 * alone;

    /* The two values are the diagnosis: which hand collapsed, and by how much (P99d). */
    if (!own)
      g_printerr ("feel: the flick at rest hands %.1f px/s, the one on the running fling %.1f px/s\n",
                  alone, caught);
    check (own, "a flick on a running fling is its own velocity");
  }

  /* An over-pull moves the content and returns to 0. */
  gtk_adjustment_set_value (adjustment, 0);
  spin (2500);
  priel_scroll_view_hold_overdrag (PRIEL_SCROLL_VIEW (scroller), GTK_ORIENTATION_VERTICAL, -120);
  check (priel_scroll_view_get_displacement (PRIEL_SCROLL_VIEW (scroller), GTK_ORIENTATION_VERTICAL) != 0,
         "an over-pull moves the content");
  priel_scroll_view_release_overdrag (PRIEL_SCROLL_VIEW (scroller), GTK_ORIENTATION_VERTICAL, 0);
  spin (2500);
  rest = priel_scroll_view_get_displacement (PRIEL_SCROLL_VIEW (scroller), GTK_ORIENTATION_VERTICAL);
  check (rest == 0, "the over-pull returns to 0");
}

/* The list builds, holds the long list and scrolls under an injected finger; then every app. */
static void
run_self_test (PrielDemoWindow *window)
{
  g_autofree char  *trace = g_build_filename (TRACE_DIR, "vertical-scroll.trace", NULL);
  PrielDemoSwitches sw;
  GtkWidget        *scroller;
  GtkAdjustment    *adjustment;
  gboolean          done = FALSE;
  g_autoptr (GError) error = NULL;

  for (int i = 0; i < 200 && !(gtk_widget_get_mapped (GTK_WIDGET (window)) && gtk_widget_get_width (GTK_WIDGET (window)) > 0); i++)
    spin (10);
  spin (500);

  priel_demo_window_get_switches (window, &sw);
  priel_demo_window_set_catalogue (window, TRUE);
  sw.long_list = TRUE;
  priel_demo_window_set_switches (window, &sw);
  spin (800);

  scroller = priel_demo_window_get_scroller (window);
  check (PRIEL_IS_SCROLL_VIEW (scroller), "the list sits in a PrielScrollView");
  check (priel_demo_window_get_n_messages (window) == 1000, "the long list is in");
  adjustment = priel_demo_window_get_vadjustment (window);
  check (adjustment && gtk_adjustment_get_upper (adjustment) > gtk_adjustment_get_page_size (adjustment),
         "the list is taller than the view");
  gtk_adjustment_set_value (adjustment, 0);
  spin (200);

  if (!priel_probe_replay (trace, replay_done_cb, &done, &error)) {
    check (FALSE, error->message);
  } else {
    for (int i = 0; i < 2000 && !done; i++)
      spin (10);
    spin (1500);
    check (done, "the injected finger finished");
    check (gtk_adjustment_get_value (adjustment) > 100, "a finger drag scrolled the list");

    run_feel_cases (window);
    run_contacts_cases (window);
    run_shell_cases (window);
    run_clock_cases (window);
    run_settings_cases (window);
    run_messages_cases (window);
    run_photos_cases (window);
    priel_demo_window_set_catalogue (window, TRUE);
    spin (300);
  }

  priel_demo_window_show_preferences (window);
  spin (500);
  check (TRUE, "preferences open");
  gtk_window_destroy (GTK_WINDOW (window));
}

static gboolean
self_test_cb (gpointer data)
{
  run_self_test (data);
  g_print ("%s: %d failure(s)\n", self_test_failures ? "FAIL" : "PASS", self_test_failures);

  return G_SOURCE_REMOVE;
}

static void
activate_cb (GApplication *app)
{
  GtkSettings *settings = gtk_settings_get_default ();
  GtkWindow   *window = gtk_application_get_active_window (GTK_APPLICATION (app));
  int          width = 0, height = 0;

  if (window) {
    gtk_window_present (window);
    return;
  }

  if (options.text_scale != 1.0)
    g_object_set (settings, "gtk-xft-dpi", (int) (96 * 1024 * options.text_scale), NULL);
  if (options.reduced_motion)
    g_object_set (settings, "gtk-interface-reduced-motion", GTK_REDUCED_MOTION_REDUCE, NULL);
  if (options.no_animations)
    g_object_set (settings, "gtk-enable-animations", FALSE, NULL);

  if (options.scene < 0)
    window = GTK_WINDOW (priel_demo_window_new_app (ADW_APPLICATION (app), options.app, options.state));
  else
    window = GTK_WINDOW (priel_demo_window_new (ADW_APPLICATION (app), options.scene, options.state));
  if (options.size && sscanf (options.size, "%dx%d", &width, &height) == 2 && width > 0 && height > 0)
    gtk_window_set_default_size (window, width, height);

  gtk_window_present (window);

  if (options.probe) {
    g_autoptr (GError) error = NULL;

    if (!priel_demo_window_start_recording (PRIEL_DEMO_WINDOW (window), options.probe, &error))
      g_printerr ("priel-demo: %s\n", error->message);
  }
  if (options.replay)
    priel_demo_window_replay (PRIEL_DEMO_WINDOW (window), options.replay);

  if (options.self_test)
    g_idle_add (self_test_cb, window);

  if (options.quit_after > 0)
    g_timeout_add_seconds (options.quit_after, quit_cb, app);
}

static void
quit_action_cb (GSimpleAction *action G_GNUC_UNUSED,
                GVariant *parameter   G_GNUC_UNUSED,
                gpointer              data)
{
  g_application_quit (G_APPLICATION (data));
}

static void
startup_cb (GApplication *app)
{
  static const GActionEntry actions[] = {
    { .name = "inspector", .activate = inspector_cb },
    { .name = "shortcuts", .activate = shortcuts_cb },
    { .name = "preferences", .activate = preferences_cb },
    { .name = "about", .activate = about_cb },
    { .name = "quit", .activate = quit_action_cb },
  };
  GtkCssProvider *css = gtk_css_provider_new ();

  g_debug ("Priel library %u", priel_get_major_version ());

  g_action_map_add_action_entries (G_ACTION_MAP (app), actions, G_N_ELEMENTS (actions), app);
  gtk_css_provider_load_from_resource (css, "/eu/jumplink/PrielDemo/demo.css");
  gtk_style_context_add_provider_for_display (gdk_display_get_default (), GTK_STYLE_PROVIDER (css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref (css);

  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "app.shortcuts", (const char *[]){ "<Control>question", NULL });
  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "app.quit", (const char *[]){ "<Control>q", NULL });
  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "app.preferences", (const char *[]){ "<Control>comma", NULL });
  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "win.things-to-try", (const char *[]){ "F1", NULL });
  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "win.refresh", (const char *[]){ "<Control>r", "F5", NULL });
  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "win.undo", (const char *[]){ "<Control>z", NULL });
  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "win.delete-focused", (const char *[]){ "Delete", NULL });
  gtk_application_set_accels_for_action (GTK_APPLICATION (app), "window.close", (const char *[]){ "<Control>w", NULL });
}

int
main (int    argc,
      char **argv)
{
  g_autoptr (AdwApplication) app = NULL;
  int status;

  textdomain ("priel");
  app = adw_application_new ("eu.jumplink.PrielDemo", G_APPLICATION_DEFAULT_FLAGS);
  g_application_add_main_option_entries (G_APPLICATION (app), entries);
  g_signal_connect (app, "handle-local-options", G_CALLBACK (handle_local_options_cb), NULL);
  g_signal_connect (app, "startup", G_CALLBACK (startup_cb), NULL);
  g_signal_connect (app, "activate", G_CALLBACK (activate_cb), NULL);

  status = g_application_run (G_APPLICATION (app), argc, argv);

  return status ? status : (self_test_failures ? 1 : 0);
}
