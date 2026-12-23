/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielContextBin on a list row (plan P18, docs/design/context-bin.md). Input is real: touch,
 * pointer and keys injected through the private compositor (bench/inject). */

#include <adwaita.h>
#include <glib/gstdio.h>
#include <priel.h>

#include "priel-context-bin-private.h"
#include "priel-test-log.h"

#define BTN_RIGHT "273"
#define KEY_MENU "0xff67"
#define KEY_SHIFT_F10 "0xffe1+0xffc7"
#define KEY_ALT_LEFT "0xffe9+0xff51"
#define KEY_ALT_RIGHT "0xffe9+0xff53"
#define KEY_BACK "0x1008ff26"

#define require(expr)                                                           \
  G_STMT_START                                                                  \
  {                                                                             \
    if (!(expr)) {                                                              \
      g_printerr ("harness: %s is false (%s:%d)\n", #expr, __FILE__, __LINE__); \
      exit (99);                                                                \
    }                                                                           \
  }                                                                             \
  G_STMT_END

typedef enum {
  INPUT_SECONDARY,
  INPUT_LONG_PRESS,
  INPUT_MENU_KEY,
  INPUT_SHIFT_F10,
  N_INPUTS
} Input;

static const char *input_names[] = { "secondary-click", "long-press", "menu-key", "shift-f10" };

typedef enum {
  SCENE_PLAIN = 0,
  SCENE_NO_MENU = 1 << 0,
  SCENE_NAVIGATION = 1 << 1,
  /* setup-menu swaps in a second model */
  SCENE_SWAP = 1 << 2,
} SceneFlags;

typedef struct
{
  GtkWidget  *window, *view, *list, *row, *bin, *child;
  GMenuModel *model, *other;
  guint       setups, maps, unmaps, activations;
  gboolean    setup_before_map, class_at_map, class_after_unmap, class_at_unmap;
  gboolean    sampling;
} Scene;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static GtkWidget *
popover (Scene *s)
{
  return priel_context_bin_get_popover (PRIEL_CONTEXT_BIN (s->bin));
}

static gboolean
popover_mapped (Scene *s)
{
  return popover (s) && gtk_widget_get_mapped (popover (s));
}

static gboolean
row_has_class (Scene *s)
{
  return gtk_widget_has_css_class (s->row, "has-open-popup");
}

static void
on_map (Scene *s)
{
  s->maps++;
  s->class_at_map = row_has_class (s);
  s->setup_before_map = s->setups == s->maps;
}

static void
on_unmap (Scene *s)
{
  s->unmaps++;
  s->class_at_unmap = row_has_class (s);
}

static void
on_setup_menu (Scene *s)
{
  s->setups++;
  if (s->other && priel_context_bin_get_menu_model (PRIEL_CONTEXT_BIN (s->bin)) != s->other)
    priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (s->bin), s->other);
}

static void
on_row_activated (GtkListBox *list   G_GNUC_UNUSED,
                  GtkListBoxRow *row G_GNUC_UNUSED,
                  Scene             *s)
{
  s->activations++;
}

static GMenuModel *
menu_model (const char *label)
{
  GMenu *menu = g_menu_new ();

  g_menu_append (menu, label, "ctx.reply");
  g_menu_append (menu, "Delete", "ctx.delete");
  return G_MENU_MODEL (menu);
}

/* Rows one to three, the middle one holds the bin. */
static Scene *
scene_new (SceneFlags flags)
{
  static const GActionEntry entries[] = { { .name = "reply" }, { .name = "delete" } };
  Scene                    *s = g_new0 (Scene, 1);
  GtkWidget                *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget                *header = gtk_label_new ("Context bin");
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();

  s->model = menu_model ("Reply");
  s->other = flags & SCENE_SWAP ? menu_model ("Swapped") : NULL;
  gtk_widget_set_size_request (header, -1, 100);
  gtk_box_append (GTK_BOX (box), header);

  s->list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (s->list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (s->list, "rich-list");
  gtk_widget_add_css_class (s->list, "flush-rows");
  for (int i = 0; i < 3; i++) {
    GtkWidget *row = gtk_list_box_row_new ();
    GtkWidget *label = gtk_label_new (i == 1 ? "Message" : "Another message");

    gtk_label_set_xalign (GTK_LABEL (label), 0);
    gtk_widget_set_size_request (label, -1, 48);
    if (i == 1) {
      s->bin = priel_context_bin_new ();
      s->child = label;
      s->row = row;
      priel_context_bin_set_child (PRIEL_CONTEXT_BIN (s->bin), label);
      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), s->bin);
    } else {
      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), label);
    }
    gtk_list_box_append (GTK_LIST_BOX (s->list), row);
  }
  g_signal_connect (s->list, "row-activated", G_CALLBACK (on_row_activated), s);
  g_signal_connect_swapped (s->bin, "setup-menu", G_CALLBACK (on_setup_menu), s);
  if (!(flags & SCENE_NO_MENU))
    priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (s->bin), s->model);
  gtk_box_append (GTK_BOX (box), s->list);

  if (popover (s)) {
    g_signal_connect_swapped (popover (s), "map", G_CALLBACK (on_map), s);
    g_signal_connect_swapped (popover (s), "unmap", G_CALLBACK (on_unmap), s);
  }

  s->window = gtk_window_new ();
  if (flags & SCENE_NAVIGATION) {
    s->view = adw_navigation_view_new ();
    adw_navigation_view_add (ADW_NAVIGATION_VIEW (s->view),
                             adw_navigation_page_new (gtk_label_new ("Root"), "Root"));
    adw_navigation_view_push (ADW_NAVIGATION_VIEW (s->view), adw_navigation_page_new (box, "Top"));
    gtk_window_set_child (GTK_WINDOW (s->window), s->view);
  } else {
    gtk_window_set_child (GTK_WINDOW (s->window), box);
  }
  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), NULL);
  gtk_widget_insert_action_group (s->window, "ctx", G_ACTION_GROUP (group));

  gtk_window_fullscreen (GTK_WINDOW (s->window));
  gtk_window_present (GTK_WINDOW (s->window));
  for (int i = 0; i < 300 && !(gtk_widget_get_mapped (s->child) && gtk_widget_get_width (s->child) > 0); i++)
    spin (10);
  require (gtk_widget_get_mapped (s->child));
  spin (flags & SCENE_NAVIGATION ? 900 : 300);
  return s;
}

static void
scene_free (Scene *s)
{
  gtk_window_destroy (GTK_WINDOW (s->window));
  spin (50);
  g_object_unref (s->model);
  g_clear_object (&s->other);
  g_free (s);
}

static graphene_point_t
at (Scene     *s,
    GtkWidget *widget,
    double     fx,
    double     fy)
{
  graphene_point_t in = GRAPHENE_POINT_INIT (gtk_widget_get_width (widget) * fx,
                                             gtk_widget_get_height (widget) * fy);
  graphene_point_t out;
  double           nx, ny;

  require (gtk_widget_compute_point (widget, s->window, &in, &out));
  gtk_native_get_surface_transform (GTK_NATIVE (s->window), &nx, &ny);
  out.x += nx;
  out.y += ny;
  return out;
}

static graphene_rect_t
menu_rect (Scene *s)
{
  GtkWidget      *pop = popover (s);
  GdkSurface     *surface = gtk_native_get_surface (GTK_NATIVE (pop));
  GtkWidget      *contents = gtk_widget_get_first_child (pop);
  graphene_rect_t bounds;
  double          nx, ny;

  while (contents && !g_str_equal (gtk_widget_get_css_name (contents), "contents"))
    contents = gtk_widget_get_next_sibling (contents);
  require (contents != NULL && surface != NULL);
  require (gtk_widget_compute_bounds (contents, pop, &bounds));
  gtk_native_get_surface_transform (GTK_NATIVE (pop), &nx, &ny);
  bounds.origin.x += gdk_popup_get_position_x (GDK_POPUP (surface)) + nx;
  bounds.origin.y += gdk_popup_get_position_y (GDK_POPUP (surface)) + ny;
  return bounds;
}

static void
on_injected (GObject *source      G_GNUC_UNUSED,
             GAsyncResult *result G_GNUC_UNUSED,
             gpointer             done)
{
  *(gboolean *) done = TRUE;
}

static void
inject (const char *mode,
        const char *a,
        const char *b,
        const char *c)
{
  const char  *argv[] = { "python3", INJECT_PROGRAM, mode, a, b, c, NULL };
  GError      *error = NULL;
  GSubprocess *proc;
  gboolean     done = FALSE;

  if (!g_str_has_prefix (mode, "--"))
    argv[2] = a, argv[3] = NULL;
  proc = g_subprocess_newv (argv, G_SUBPROCESS_FLAGS_NONE, &error);
  require (error == NULL);
  g_subprocess_wait_async (proc, NULL, on_injected, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  require (g_subprocess_get_successful (proc));
  spin (500);
  g_object_unref (proc);
}

static void
click_secondary (graphene_point_t p)
{
  g_autofree char *x = g_strdup_printf ("%d", (int) p.x);
  g_autofree char *y = g_strdup_printf ("%d", (int) p.y);

  inject ("--click", BTN_RIGHT, x, y);
}

static void
scroll_at (graphene_point_t p)
{
  g_autofree char *x = g_strdup_printf ("%d", (int) p.x);
  g_autofree char *y = g_strdup_printf ("%d", (int) p.y);

  inject ("--scroll", x, y, NULL);
}

static void
keys (const char *chord)
{
  inject ("--keys", chord, NULL, NULL);
}

static void
touch (const char *samples)
{
  g_autofree char *path = NULL;
  int              fd = g_file_open_tmp ("priel-context-XXXXXX.trace", &path, NULL);

  require (fd >= 0);
  close (fd);
  require (g_file_set_contents (path, samples, -1, NULL));
  inject ("trace", path, NULL, NULL);
  g_unlink (path);
}

static void
long_press (graphene_point_t p)
{
  g_autofree char *samples = g_strdup_printf ("0 %d %d\n900 %d %d\n", (int) p.x, (int) p.y,
                                              (int) p.x, (int) p.y);

  touch (samples);
}

static void
open_by (Scene *s,
         Input  input)
{
  switch (input) {
  case INPUT_SECONDARY:
    click_secondary (at (s, s->row, 0.5, 0.5));
    break;
  case INPUT_LONG_PRESS:
    long_press (at (s, s->row, 0.5, 0.5));
    break;
  case INPUT_MENU_KEY:
    require (gtk_widget_grab_focus (s->row));
    keys (KEY_MENU);
    break;
  case INPUT_SHIFT_F10:
    require (gtk_widget_grab_focus (s->row));
    keys (KEY_SHIFT_F10);
    break;
  default:
    g_assert_not_reached ();
  }
}

static void
close_menu (Scene *s)
{
  priel_context_bin_popdown (PRIEL_CONTEXT_BIN (s->bin));
  spin (400);
}

/* 1. Four ways in, one menu: setup-menu first, the class on the row exactly while mapped. */

static void
test_inputs (void)
{
  for (int i = 0; i < N_INPUTS; i++) {
    Scene *s = scene_new (SCENE_PLAIN);

    g_test_message ("input %s", input_names[i]);
    require (popover (s) != NULL);
    g_assert_false (row_has_class (s));
    open_by (s, i);
    g_assert_cmpuint (s->maps, ==, 1);
    g_assert_cmpuint (s->setups, ==, 1);
    g_assert_true (s->setup_before_map);
    g_assert_true (popover_mapped (s));
    g_assert_true (s->class_at_map);
    g_assert_true (row_has_class (s));
    g_assert_cmpuint (s->activations, ==, 0);
    g_assert_cmpint (priel_context_bin_get_last_touch (PRIEL_CONTEXT_BIN (s->bin)), ==, i == INPUT_LONG_PRESS);
    close_menu (s);
    g_assert_cmpuint (s->unmaps, ==, 1);
    g_assert_false (s->class_at_unmap);
    g_assert_false (row_has_class (s));
    /* No second emission after closing. */
    g_assert_cmpuint (s->setups, ==, 1);
    scene_free (s);
  }
}

/* 2. A scroll over the row opens nothing. */

static void
test_scroll (void)
{
  Scene *s = scene_new (SCENE_PLAIN);

  scroll_at (at (s, s->row, 0.5, 0.5));
  g_assert_cmpuint (s->maps, ==, 0);
  g_assert_cmpuint (s->setups, ==, 0);
  g_assert_false (row_has_class (s));
  scene_free (s);
}

/* 3. The release after a long press activates nothing; a tap activates. */

static void
test_release (void)
{
  Scene *s = scene_new (SCENE_PLAIN);

  long_press (at (s, s->row, 0.5, 0.5));
  require (s->maps == 1);
  g_assert_cmpuint (s->activations, ==, 0);
  g_assert_true (popover_mapped (s));
  scene_free (s);
}

static void
test_tap_activates (void)
{
  Scene           *s = scene_new (SCENE_PLAIN);
  graphene_point_t p = at (s, s->row, 0.5, 0.5);
  g_autofree char *samples = g_strdup_printf ("0 %d %d\n", (int) p.x, (int) p.y);

  touch (samples);
  g_assert_cmpuint (s->activations, ==, 1);
  g_assert_cmpuint (s->maps, ==, 0);
  scene_free (s);
}

/* 4. The setup moment: a model swapped in the handler is the one shown, from every input. */

static void
test_setup_moment (void)
{
  for (int i = 0; i < N_INPUTS; i++) {
    Scene *s = scene_new (SCENE_SWAP);

    g_test_message ("input %s", input_names[i]);
    g_assert_true (priel_context_bin_get_menu_model (PRIEL_CONTEXT_BIN (s->bin)) == s->model);
    open_by (s, i);
    require (s->maps == 1);
    g_assert_cmpuint (s->setups, ==, 1);
    g_assert_true (gtk_popover_menu_get_menu_model (GTK_POPOVER_MENU (popover (s))) == s->other);
    g_assert_true (priel_context_bin_get_menu_model (PRIEL_CONTEXT_BIN (s->bin)) == s->other);
    scene_free (s);
  }
}

/* 5. Back: the first press closes the menu and the page stays, the second goes back. */

static void
back_two_presses (const char *chord,
                  gboolean    rtl)
{
  Scene             *s;
  AdwNavigationView *view;

  if (rtl)
    gtk_widget_set_default_direction (GTK_TEXT_DIR_RTL);
  s = scene_new (SCENE_NAVIGATION);
  view = ADW_NAVIGATION_VIEW (s->view);
  require (g_str_equal (adw_navigation_page_get_title (adw_navigation_view_get_visible_page (view)), "Top"));
  priel_context_bin_popup (PRIEL_CONTEXT_BIN (s->bin));
  spin (400);
  require (popover_mapped (s));

  keys (chord);
  spin (800);
  g_assert_false (popover_mapped (s));
  g_assert_cmpstr (adw_navigation_page_get_title (adw_navigation_view_get_visible_page (view)), ==, "Top");

  keys (chord);
  spin (1000);
  g_assert_cmpstr (adw_navigation_page_get_title (adw_navigation_view_get_visible_page (view)), ==, "Root");
  if (rtl)
    gtk_widget_set_default_direction (GTK_TEXT_DIR_LTR);
  scene_free (s);
}

static void
test_back_alt_left (void)
{
  back_two_presses (KEY_ALT_LEFT, FALSE);
}

static void
test_back_key (void)
{
  back_two_presses (KEY_BACK, FALSE);
}

static void
test_back_alt_right_rtl (void)
{
  back_two_presses (KEY_ALT_RIGHT, TRUE);
}

/* 6. Keyboard anchor: bottom start corner, mirrored in RTL. */

static void
keyboard_anchor (gboolean rtl)
{
  Scene           *s;
  graphene_point_t corner;
  graphene_rect_t  menu;

  if (rtl)
    gtk_widget_set_default_direction (GTK_TEXT_DIR_RTL);
  s = scene_new (SCENE_PLAIN);
  priel_context_bin_popup (PRIEL_CONTEXT_BIN (s->bin));
  spin (400);
  require (popover_mapped (s));
  corner = at (s, s->bin, rtl ? 1 : 0, 1);
  menu = menu_rect (s);
  g_test_message ("corner %.0f,%.0f; menu %.0f,%.0f %.0fx%.0f", corner.x, corner.y, menu.origin.x,
                  menu.origin.y, menu.size.width, menu.size.height);
  g_assert_cmpfloat_with_epsilon (menu.origin.x + (rtl ? menu.size.width : 0), corner.x, 1);
  g_assert_cmpfloat_with_epsilon (menu.origin.y, corner.y, 1);
  if (rtl)
    gtk_widget_set_default_direction (GTK_TEXT_DIR_LTR);
  scene_free (s);
}

static void
test_anchor_ltr (void)
{
  keyboard_anchor (FALSE);
}

static void
test_anchor_rtl (void)
{
  keyboard_anchor (TRUE);
}

/* The menu opens at the press point, no arrow, start aligned. */

static void
test_at_press_point (void)
{
  Scene           *s = scene_new (SCENE_PLAIN);
  graphene_point_t p = at (s, s->row, 0.25, 0.5);
  graphene_rect_t  menu;

  click_secondary (p);
  require (s->maps == 1);
  menu = menu_rect (s);
  g_assert_false (gtk_popover_get_has_arrow (GTK_POPOVER (popover (s))));
  g_assert_cmpfloat_with_epsilon (menu.origin.x, (int) p.x, 1);
  g_assert_cmpfloat_with_epsilon (menu.origin.y, (int) p.y + 1, 1);
  scene_free (s);
}

/* The row's edge opens the menu too (flush-rows). */

static void
test_row_edge (void)
{
  Scene           *s = scene_new (SCENE_PLAIN);
  graphene_rect_t  border;
  graphene_point_t inside = at (s, s->bin, 0, 0.5), edge;
  double           nx, ny;

  require (gtk_widget_compute_bounds (s->row, s->window, &border));
  gtk_native_get_surface_transform (GTK_NATIVE (s->window), &nx, &ny);
  edge = GRAPHENE_POINT_INIT (border.origin.x + nx + 1, inside.y);
  g_assert_cmpfloat_with_epsilon (inside.x, edge.x - 1, 1);
  long_press (edge);
  g_assert_cmpuint (s->maps, ==, 1);
  scene_free (s);
}

/* 7. Without a menu: nothing is claimed, the tap activates, the setup signal stays silent. */

static void
test_no_menu (void)
{
  Scene           *s = scene_new (SCENE_NO_MENU);
  g_autofree char *popup = NULL;

  g_assert_null (popover (s));
  popup = gtk_test_accessible_check_property (GTK_ACCESSIBLE (s->row), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, TRUE);
  g_assert_nonnull (popup);
  long_press (at (s, s->row, 0.5, 0.5));
  click_secondary (at (s, s->row, 0.5, 0.5));
  g_assert_cmpuint (s->setups, ==, 0);
  g_assert_false (row_has_class (s));
  priel_context_bin_popup (PRIEL_CONTEXT_BIN (s->bin));
  g_assert_cmpuint (s->setups, ==, 0);
  scene_free (s);
}

/* The model gains an item: the menu appears; loses the last: it goes. */

static void
test_model_changes (void)
{
  Scene *s = scene_new (SCENE_NO_MENU);
  GMenu *menu = g_menu_new ();

  priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (s->bin), G_MENU_MODEL (menu));
  g_assert_null (popover (s));
  g_menu_append (menu, "Reply", "ctx.reply");
  g_assert_nonnull (popover (s));
  g_assert_true (priel_context_bin_get_host (PRIEL_CONTEXT_BIN (s->bin)) == s->row);
  g_menu_remove (menu, 0);
  spin (100);
  g_assert_null (popover (s));
  g_object_unref (menu);
  scene_free (s);
}

/* A recycled row whose new item has no menu: the menu of the item before must not open. */
static void
drop_menu_cb (GtkWidget *bin)
{
  priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (bin), NULL);
}

static void
test_setup_drops_menu (void)
{
  Scene *s = scene_new (SCENE_PLAIN);

  g_signal_connect (s->bin, "setup-menu", G_CALLBACK (drop_menu_cb), NULL);
  priel_context_bin_popup (PRIEL_CONTEXT_BIN (s->bin));
  if (popover (s))
    g_assert_cmpint (g_menu_model_get_n_items (gtk_popover_menu_get_menu_model (GTK_POPOVER_MENU (popover (s)))), ==, 0);
  scene_free (s);
}

int
main (int   argc,
      char *argv[])
{
  g_setenv ("GTK_A11Y", "test", TRUE);
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/context-bin/inputs", test_inputs);
  g_test_add_func ("/context-bin/scroll-opens-nothing", test_scroll);
  g_test_add_func ("/context-bin/release-activates-nothing", test_release);
  g_test_add_func ("/context-bin/tap-activates", test_tap_activates);
  g_test_add_func ("/context-bin/setup-moment", test_setup_moment);
  g_test_add_func ("/context-bin/back/alt-left", test_back_alt_left);
  g_test_add_func ("/context-bin/back/back-key", test_back_key);
  g_test_add_func ("/context-bin/back/alt-right-rtl", test_back_alt_right_rtl);
  g_test_add_func ("/context-bin/anchor/ltr", test_anchor_ltr);
  g_test_add_func ("/context-bin/anchor/rtl", test_anchor_rtl);
  g_test_add_func ("/context-bin/at-press-point", test_at_press_point);
  g_test_add_func ("/context-bin/row-edge", test_row_edge);
  g_test_add_func ("/context-bin/no-menu", test_no_menu);
  g_test_add_func ("/context-bin/model-changes", test_model_changes);
  g_test_add_func ("/context-bin/setup-drops-menu", test_setup_drops_menu);
  return g_test_run ();
}
