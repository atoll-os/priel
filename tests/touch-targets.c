/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* `.priel-touch` (docs/design/touch-targets.md): each kind of button in a header bar has 44 px for a finger,
 * and every pixel of it is that of the same button in a stock header bar, at rest and with the focus. */

#include <adwaita.h>
#include <priel.h>

#define WIDTH 360
#define TARGET 44
#define SEEN 34
/* The focus ring of a filled button ends 3 px outside of it. */
#define AROUND 3

typedef struct
{
  GtkWidget *bar;
  GPtrArray *buttons;
} Bar;

typedef struct
{
  const char *name;
  GtkWidget *(*start) (void);
  GtkWidget *(*end) (void);
  /* Buttons that are one shape: only the height is held, and the ring keeps clear of the inner edge. */
  gboolean joined;
} Kind;

static GtkWidget *
with_class (GtkWidget *widget, const char *css_class)
{
  gtk_widget_add_css_class (widget, css_class);
  return widget;
}

static GtkWidget *
icon_new (void)
{
  return gtk_button_new_from_icon_name ("list-add-symbolic");
}

static GtkWidget *
toggle_new (void)
{
  return g_object_new (GTK_TYPE_TOGGLE_BUTTON, "icon-name", "edit-find-symbolic", "active", TRUE, NULL);
}

static GtkWidget *
text_new (void)
{
  return gtk_button_new_with_label ("Cancel");
}

static GtkWidget *
suggested_new (void)
{
  return with_class (gtk_button_new_with_label ("Save"), "suggested-action");
}

static GtkWidget *
destructive_new (void)
{
  return with_class (gtk_button_new_with_label ("Delete"), "destructive-action");
}

static GtkWidget *
raised_new (void)
{
  return with_class (icon_new (), "raised");
}

static GtkWidget *
circular_new (void)
{
  return with_class (raised_new (), "circular");
}

static GtkWidget *
menu_new (void)
{
  return g_object_new (GTK_TYPE_MENU_BUTTON, "icon-name", "open-menu-symbolic", "popover", gtk_popover_new (), NULL);
}

static GtkWidget *
suggested_menu_new (void)
{
  return with_class (menu_new (), "suggested-action");
}

static GtkWidget *
linked_new (void)
{
  GtkWidget *box = with_class (gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0), "linked");

  gtk_box_append (GTK_BOX (box), gtk_button_new_from_icon_name ("go-up-symbolic"));
  gtk_box_append (GTK_BOX (box), gtk_button_new_from_icon_name ("list-add-symbolic"));
  gtk_box_append (GTK_BOX (box), gtk_button_new_from_icon_name ("go-down-symbolic"));
  return box;
}

static GtkWidget *
split_new (void)
{
  return g_object_new (ADW_TYPE_SPLIT_BUTTON, "icon-name", "document-open-symbolic", "popover", gtk_popover_new (), NULL);
}

static GtkWidget *
suggested_split_new (void)
{
  return with_class (g_object_new (ADW_TYPE_SPLIT_BUTTON, "label", "Go", "popover", gtk_popover_new (), NULL), "suggested-action");
}

static const Kind kinds[] = {
  { "icon", icon_new, toggle_new, FALSE },
  { "text", text_new, suggested_new, FALSE },
  { "filled", destructive_new, raised_new, FALSE },
  { "menu", suggested_menu_new, menu_new, FALSE },
  { "circular", circular_new, icon_new, FALSE },
  { "linked", linked_new, NULL, TRUE },
  { "split", split_new, suggested_split_new, TRUE },
};

static void
spin (guint ms)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);

  g_timeout_add_once (ms, (GSourceOnceFunc) g_main_loop_quit, loop);
  g_main_loop_run (loop);
}

static void
collect (GtkWidget *widget, GPtrArray *buttons)
{
  if (g_str_equal (gtk_widget_get_css_name (widget), "button") && gtk_widget_get_mapped (widget))
    g_ptr_array_add (buttons, widget);
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    collect (child, buttons);
}

static Bar
bar_new (const Kind *kind, GtkWidget *box, gboolean touch)
{
  Bar        bar = { adw_header_bar_new (), g_ptr_array_new () };
  GtkWidget *around = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  adw_header_bar_set_title_widget (ADW_HEADER_BAR (bar.bar), gtk_label_new ("T"));
  adw_header_bar_pack_start (ADW_HEADER_BAR (bar.bar), kind->start ());
  if (kind->end)
    adw_header_bar_pack_end (ADW_HEADER_BAR (bar.bar), kind->end ());
  if (touch)
    gtk_widget_add_css_class (around, "priel-touch");
  gtk_box_append (GTK_BOX (around), bar.bar);
  gtk_box_append (GTK_BOX (box), around);
  return bar;
}

static graphene_rect_t
bounds (GtkWidget *widget)
{
  graphene_rect_t rect;

  g_assert_true (gtk_widget_compute_bounds (widget, GTK_WIDGET (gtk_widget_get_root (widget)), &rect));
  return rect;
}

static gboolean
hits (GtkWidget *button, double x, double y)
{
  GtkWidget *picked = gtk_widget_pick (GTK_WIDGET (gtk_widget_get_root (button)), x, y, GTK_PICK_DEFAULT);

  return picked && (picked == button || gtk_widget_is_ancestor (picked, button));
}

/* What a finger finds, from the middle outwards. */
static void
measure_target (GtkWidget *button, int *width, int *height)
{
  graphene_rect_t  rect = bounds (button);
  graphene_point_t c;
  static const int dirs[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
  double           reach[4];

  graphene_rect_get_center (&rect, &c);
  for (guint i = 0; i < 4; i++) {
    double d = 0;

    while (hits (button, c.x + dirs[i][0] * (d + 0.5), c.y + dirs[i][1] * (d + 0.5)))
      d += 0.5;
    reach[i] = d;
  }
  *width = (int) round (reach[0] + reach[1]);
  *height = (int) round (reach[2] + reach[3]);
}

/* The picture of the rectangle, with AROUND px on each side. */
static GBytes *
picture (GtkWidget *window, graphene_rect_t rect)
{
  g_autoptr (GdkPaintable) paintable = gtk_widget_paintable_new (window);
  g_autoptr (GtkSnapshot) snapshot = gtk_snapshot_new ();
  g_autoptr (GskRenderNode) node = NULL;
  g_autoptr (GdkTexture) texture = NULL;
  gsize   stride, size;
  guchar *data;

  graphene_rect_inset (&rect, -AROUND, -AROUND);
  gdk_paintable_snapshot (paintable, GDK_SNAPSHOT (snapshot), gtk_widget_get_width (window), gtk_widget_get_height (window));
  node = gtk_snapshot_free_to_node (g_steal_pointer (&snapshot));
  texture = gsk_renderer_render_texture (gtk_native_get_renderer (GTK_NATIVE (window)), node, &rect);
  stride = (gsize) gdk_texture_get_width (texture) * 4;
  size = stride * gdk_texture_get_height (texture);
  data = g_malloc (size);
  gdk_texture_download (texture, data, stride);
  return g_bytes_new_take (data, size);
}

/* Where the button that the eye sees is: its content is as far from the edge as in the stock button. */
static graphene_rect_t
seen (GtkWidget *button, GtkWidget *stock)
{
  graphene_rect_t rect = bounds (stock);
  graphene_rect_t content = bounds (gtk_widget_get_first_child (button));
  graphene_rect_t stock_content = bounds (gtk_widget_get_first_child (stock));

  graphene_rect_offset (&rect, content.origin.x - stock_content.origin.x, content.origin.y - stock_content.origin.y);
  return rect;
}

static void
assert_same_picture (GtkWidget *window, GtkWidget *stock, GtkWidget *touch, gboolean focus)
{
  g_autoptr (GBytes) a = NULL, b = NULL;

  gtk_window_set_focus (GTK_WINDOW (window), focus ? stock : NULL);
  gtk_window_set_focus_visible (GTK_WINDOW (window), focus);
  spin (60);
  a = picture (window, bounds (stock));
  gtk_window_set_focus (GTK_WINDOW (window), focus ? touch : NULL);
  gtk_window_set_focus_visible (GTK_WINDOW (window), focus);
  spin (60);
  b = picture (window, seen (touch, stock));
  g_assert_cmpuint (g_bytes_get_size (a), ==, g_bytes_get_size (b));
  if (!g_bytes_equal (a, b)) {
    const guchar *da = g_bytes_get_data (a, NULL), *db = g_bytes_get_data (b, NULL);
    guint         n = 0;

    for (gsize i = 0; i < g_bytes_get_size (a); i += 4)
      n += memcmp (da + i, db + i, 4) != 0;
    g_test_message ("%u pixels differ, focus %d", n, focus);
    g_test_fail ();
  }
}

static void
test_kind (gconstpointer data)
{
  const Kind *kind = data;
  GtkWidget  *window = gtk_window_new ();
  GtkWidget  *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  Bar         stock = bar_new (kind, box, FALSE);
  Bar         touch = bar_new (kind, box, TRUE);

  gtk_window_set_decorated (GTK_WINDOW (window), FALSE);
  gtk_window_set_default_size (GTK_WINDOW (window), WIDTH, 120);
  gtk_window_set_child (GTK_WINDOW (window), box);
  gtk_window_present (GTK_WINDOW (window));
  spin (400);

  collect (stock.bar, stock.buttons);
  collect (touch.bar, touch.buttons);
  g_assert_cmpuint (stock.buttons->len, ==, touch.buttons->len);
  g_assert_cmpuint (stock.buttons->len, >, 0);
  g_assert_cmpint (gtk_widget_get_height (stock.bar), ==, gtk_widget_get_height (touch.bar));

  for (guint i = 0; i < stock.buttons->len; i++) {
    GtkWidget *a = stock.buttons->pdata[i], *b = touch.buttons->pdata[i];
    int        aw, ah, bw, bh;

    measure_target (a, &aw, &ah);
    measure_target (b, &bw, &bh);
    g_test_message ("%s %u: %d x %d, was %d x %d", kind->name, i, bw, bh, aw, ah);
    g_assert_cmpint (ah, ==, SEEN);
    g_assert_cmpint (bh, ==, TARGET);
    if (kind->joined)
      g_assert_cmpint (bw, >=, aw);
    else
      g_assert_cmpint (bw, ==, aw + TARGET - SEEN);
    assert_same_picture (window, a, b, FALSE);
    if (!kind->joined)
      assert_same_picture (window, a, b, TRUE);
  }

  g_ptr_array_unref (stock.buttons);
  g_ptr_array_unref (touch.buttons);
  gtk_window_destroy (GTK_WINDOW (window));
}

int
main (int argc, char *argv[])
{
  static const char *const contrasts[] = { "normal", "more" };

  g_test_init (&argc, &argv, NULL);
  priel_init ();
  g_object_set (gtk_settings_get_default (), "gtk-enable-animations", FALSE, NULL);
  if (g_getenv ("TOUCH_TARGETS_RTL"))
    gtk_widget_set_default_direction (GTK_TEXT_DIR_RTL);
  for (guint i = 0; i < G_N_ELEMENTS (kinds); i++) {
    g_autofree char *path = g_strdup_printf ("/touch-targets/%s/%s/%s", g_getenv ("TOUCH_TARGETS_RTL") ? "rtl" : "ltr",
                                             contrasts[g_getenv ("ADW_DEBUG_HIGH_CONTRAST") != NULL], kinds[i].name);

    g_test_add_data_func (path, &kinds[i], test_kind);
  }
  return g_test_run ();
}
