/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-photos.h"

#include <glib/gi18n.h>
#include <math.h>

#include "demo-haptics.h"
#include "demo-large-title.h"
#include "priel-media-viewer-private.h"
#include "priel-pinned-header-private.h"
#include "priel-scroll-view-private.h"

#define N_PHOTOS 120
#define PER_ROW 3

static const guint month_sizes[12] = { 14, 9, 12, 7, 11, 10, 8, 13, 9, 10, 8, 9 };
static guint       photo_month[N_PHOTOS];

static void
init_months (void)
{
  guint p = 0;

  if (photo_month[N_PHOTOS - 1])
    return;
  for (guint m = 0; m < G_N_ELEMENTS (month_sizes); m++)
    for (guint k = 0; k < month_sizes[m]; k++)
      photo_month[p++] = m;
}

/* ---- the generated photos ---- */

static double
hash01 (int photo,
        int k)
{
  double x = sin (photo * 12.9898 + k * 78.233) * 43758.5453;

  return x - floor (x);
}

static void
hsv_rgb (double  h,
         double  s,
         double  v,
         double *r,
         double *g,
         double *b)
{
  double c, x, m;
  int    sector;

  h = fmod (h, 360);
  if (h < 0)
    h += 360;
  c = v * s;
  x = c * (1 - fabs (fmod (h / 60, 2) - 1));
  m = v - c;
  sector = (int) (h / 60);
  switch (sector) {
  case 0:
    *r = c;
    *g = x;
    *b = 0;
    break;
  case 1:
    *r = x;
    *g = c;
    *b = 0;
    break;
  case 2:
    *r = 0;
    *g = c;
    *b = x;
    break;
  case 3:
    *r = 0;
    *g = x;
    *b = c;
    break;
  case 4:
    *r = x;
    *g = 0;
    *b = c;
    break;
  default:
    *r = c;
    *g = 0;
    *b = x;
    break;
  }
  *r += m;
  *g += m;
  *b += m;
}

static void
stop (cairo_pattern_t *pattern,
      double           offset,
      double           h,
      double           s,
      double           v)
{
  double r, g, b;

  hsv_rgb (h, s, v, &r, &g, &b);
  cairo_pattern_add_color_stop_rgb (pattern, offset, r, g, b);
}

static gboolean
photo_portrait (int photo)
{
  return photo % 5 == 0;
}

/* Sky, a sun or moon, clouds and three hills: six themes, each photo its own jitter. */
static void
paint_photo (cairo_t *cr,
             double   w,
             double   h,
             int      photo)
{
  static const double hues[6] = { 18, 125, 205, 38, 255, 190 };
  int                 theme = photo % 6;
  gboolean            night = theme == 4;
  double              hue = hues[theme] + (hash01 (photo, 0) - 0.5) * 30;
  cairo_pattern_t    *sky = cairo_pattern_create_linear (0, 0, 0, h);
  cairo_pattern_t    *glow;
  double              cx = w * (0.2 + 0.6 * hash01 (photo, 1));
  double              cy = h * (0.2 + 0.2 * hash01 (photo, 2));
  double              rad = h * (0.05 + 0.05 * hash01 (photo, 3));
  double              r, g, b;

  stop (sky, 0, hue - 25, 0.65, night ? 0.2 : 0.55);
  stop (sky, 0.55, hue, 0.5, night ? 0.35 : 0.85);
  stop (sky, 1, hue + 25, 0.35, night ? 0.5 : 0.98);
  cairo_set_source (cr, sky);
  cairo_paint (cr);
  cairo_pattern_destroy (sky);

  glow = cairo_pattern_create_radial (cx, cy, rad * 0.3, cx, cy, rad * 4);
  cairo_pattern_add_color_stop_rgba (glow, 0, 1, 1, 0.9, 0.55);
  cairo_pattern_add_color_stop_rgba (glow, 1, 1, 1, 0.9, 0);
  cairo_set_source (cr, glow);
  cairo_paint (cr);
  cairo_pattern_destroy (glow);
  cairo_set_source_rgba (cr, 1, 0.98, night ? 0.85 : 0.8, 0.95);
  cairo_arc (cr, cx, cy, rad, 0, 2 * G_PI);
  cairo_fill (cr);

  for (int i = 0; i < 3; i++) {
    double x = w * hash01 (photo, 10 + i), y = h * (0.12 + 0.3 * hash01 (photo, 20 + i));
    double sx = w * (0.08 + 0.1 * hash01 (photo, 30 + i));

    cairo_save (cr);
    cairo_translate (cr, x, y);
    cairo_scale (cr, sx, sx * 0.3);
    cairo_set_source_rgba (cr, 1, 1, 1, night ? 0.1 : 0.28);
    cairo_arc (cr, 0, 0, 1, 0, 2 * G_PI);
    cairo_fill (cr);
    cairo_restore (cr);
  }

  for (int l = 0; l < 3; l++) {
    double y0 = h * (0.55 + 0.12 * l + 0.06 * hash01 (photo, 40 + l));
    double a = h * (0.06 + 0.12 * hash01 (photo, 50 + l)), c = h * (0.04 + 0.1 * hash01 (photo, 60 + l));

    cairo_move_to (cr, 0, y0);
    cairo_curve_to (cr, w * 0.3, y0 - a, w * 0.6, y0 + c, w, y0 - h * 0.04 * hash01 (photo, 70 + l));
    cairo_line_to (cr, w, h);
    cairo_line_to (cr, 0, h);
    cairo_close_path (cr);
    hsv_rgb (hue + 12 * l + (theme == 1 ? 10 : 0), 0.45 + 0.1 * l, (night ? 0.28 : 0.66) - 0.17 * l, &r, &g, &b);
    cairo_set_source_rgb (cr, r, g, b);
    cairo_fill (cr);
  }
}

static GdkTexture *
render_texture (int photo,
                int long_side)
{
  gboolean         portrait = photo_portrait (photo);
  int              w = portrait ? long_side * 2 / 3 : long_side;
  int              h = portrait ? long_side : long_side * 2 / 3;
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, w, h);
  cairo_t         *cr = cairo_create (surface);
  GdkTexture      *texture;
  g_autoptr (GBytes) bytes = NULL;
  int stride;

  cairo_scale (cr, w / (portrait ? 800.0 : 1200.0), h / (portrait ? 1200.0 : 800.0));
  paint_photo (cr, portrait ? 800 : 1200, portrait ? 1200 : 800, photo);
  cairo_destroy (cr);
  cairo_surface_flush (surface);
  stride = cairo_image_surface_get_stride (surface);
  bytes = g_bytes_new (cairo_image_surface_get_data (surface), (gsize) stride * h);
  texture = gdk_memory_texture_new (w, h,
                                    G_BYTE_ORDER == G_LITTLE_ENDIAN ? GDK_MEMORY_B8G8R8A8_PREMULTIPLIED
                                                                    : GDK_MEMORY_A8R8G8B8_PREMULTIPLIED,
                                    bytes, stride);
  cairo_surface_destroy (surface);

  return texture;
}

static GHashTable *small_cache, *big_cache;
static GQueue      big_order = G_QUEUE_INIT;

/* The tiles' pictures, kept; the viewer's, the last eight. */
static GdkTexture *
texture_small (int photo)
{
  GdkTexture *texture;

  if (!small_cache)
    small_cache = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, g_object_unref);
  texture = g_hash_table_lookup (small_cache, GINT_TO_POINTER (photo + 1));
  if (!texture) {
    texture = render_texture (photo, 360);
    g_hash_table_insert (small_cache, GINT_TO_POINTER (photo + 1), texture);
  }

  return texture;
}

static GdkTexture *
texture_big (int photo)
{
  GdkTexture *texture;

  if (!big_cache)
    big_cache = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, g_object_unref);
  texture = g_hash_table_lookup (big_cache, GINT_TO_POINTER (photo + 1));
  if (!texture) {
    texture = render_texture (photo, 1800);
    g_hash_table_insert (big_cache, GINT_TO_POINTER (photo + 1), texture);
    g_queue_push_tail (&big_order, GINT_TO_POINTER (photo + 1));
    if (g_queue_get_length (&big_order) > 8)
      g_hash_table_remove (big_cache, g_queue_pop_head (&big_order));
  }

  return texture;
}

/* ---- a tile: a square cut of one photo ---- */

#define DEMO_TYPE_PICTURE (demo_picture_get_type ())
G_DECLARE_FINAL_TYPE (DemoPicture, demo_picture, DEMO, PICTURE, GtkWidget)

struct _DemoPicture
{
  GtkWidget parent_instance;
  int       photo;
  gboolean  selected;
};

G_DEFINE_FINAL_TYPE (DemoPicture, demo_picture, GTK_TYPE_WIDGET)

static GtkSizeRequestMode
demo_picture_get_request_mode (GtkWidget *widget G_GNUC_UNUSED)
{
  return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH;
}

static void
demo_picture_measure (GtkWidget *widget          G_GNUC_UNUSED,
                      GtkOrientation orientation G_GNUC_UNUSED,
                      int                        for_size,
                      int                       *minimum,
                      int                       *natural,
                      int                       *minimum_baseline,
                      int                       *natural_baseline)
{
  int size = for_size > 0 ? for_size : 40;

  *minimum = orientation == GTK_ORIENTATION_VERTICAL ? size : 40;
  *natural = orientation == GTK_ORIENTATION_VERTICAL ? size : 120;
  *minimum_baseline = *natural_baseline = -1;
}

static void
demo_picture_snapshot (GtkWidget   *widget,
                       GtkSnapshot *snapshot)
{
  DemoPicture    *self = DEMO_PICTURE (widget);
  double          w = gtk_widget_get_width (widget), h = gtk_widget_get_height (widget);
  double          inset = self->selected ? MIN (w, h) * 0.1 : 0;
  double          aw = w - 2 * inset, ah = h - 2 * inset, pw, ph, s;
  GdkTexture     *texture;
  graphene_rect_t clip;

  if (self->photo < 0)
    return;
  texture = texture_small (self->photo);
  pw = gdk_texture_get_width (texture);
  ph = gdk_texture_get_height (texture);
  s = MAX (aw / pw, ah / ph);
  graphene_rect_init (&clip, inset, inset, aw, ah);
  gtk_snapshot_push_clip (snapshot, &clip);
  gtk_snapshot_append_scaled_texture (snapshot, texture, GSK_SCALING_FILTER_TRILINEAR,
                                      &GRAPHENE_RECT_INIT (inset + (aw - pw * s) / 2, inset + (ah - ph * s) / 2, pw * s, ph * s));
  gtk_snapshot_pop (snapshot);
}

static void
demo_picture_class_init (DemoPictureClass *klass)
{
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  widget_class->get_request_mode = demo_picture_get_request_mode;
  widget_class->measure = demo_picture_measure;
  widget_class->snapshot = demo_picture_snapshot;
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_IMG);
}

static void
demo_picture_init (DemoPicture *self)
{
  self->photo = -1;
  gtk_widget_set_hexpand (GTK_WIDGET (self), TRUE);
  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);
}

static void
demo_picture_set (DemoPicture *self,
                  int          photo,
                  gboolean     selected)
{
  if (self->photo == photo && self->selected == selected)
    return;
  self->photo = photo;
  self->selected = selected;
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

/* ---- the viewer's picture: one photo, drawn in the rect the viewer allocates ---- */

#define DEMO_TYPE_BIG_PICTURE (demo_big_picture_get_type ())
G_DECLARE_FINAL_TYPE (DemoBigPicture, demo_big_picture, DEMO, BIG_PICTURE, GtkWidget)

struct _DemoBigPicture
{
  GtkWidget parent_instance;
  int       photo;
};

G_DEFINE_FINAL_TYPE (DemoBigPicture, demo_big_picture, GTK_TYPE_WIDGET)

/* The natural size is the photo's aspect, which is all the viewer reads from it. */
static void
demo_big_picture_measure (GtkWidget     *widget,
                          GtkOrientation orientation,
                          int for_size   G_GNUC_UNUSED,
                          int           *minimum,
                          int           *natural,
                          int           *minimum_baseline,
                          int           *natural_baseline)
{
  DemoBigPicture *self = DEMO_BIG_PICTURE (widget);
  gboolean        portrait = photo_portrait (self->photo);
  int             size = (orientation == GTK_ORIENTATION_HORIZONTAL) == portrait ? 200 : 300;

  *minimum = *natural = size;
  *minimum_baseline = *natural_baseline = -1;
}

static void
demo_big_picture_snapshot (GtkWidget   *widget,
                           GtkSnapshot *snapshot)
{
  DemoBigPicture *self = DEMO_BIG_PICTURE (widget);

  gtk_snapshot_append_scaled_texture (snapshot, texture_big (self->photo), GSK_SCALING_FILTER_LINEAR,
                                      &GRAPHENE_RECT_INIT (0, 0, gtk_widget_get_width (widget), gtk_widget_get_height (widget)));
}

static void
demo_big_picture_class_init (DemoBigPictureClass *klass)
{
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  widget_class->measure = demo_big_picture_measure;
  widget_class->snapshot = demo_big_picture_snapshot;
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_IMG);
}

static void
demo_big_picture_init (DemoBigPicture *self)
{
  self->photo = -1;
}

/* ---- the strips: the photos of a month, three to a row, as a list model with sections ---- */

typedef struct
{
  guint month, start, count;
} Strip;

#define DEMO_TYPE_STRIPS (demo_strips_get_type ())
G_DECLARE_FINAL_TYPE (DemoStrips, demo_strips, DEMO, STRIPS, GObject)

struct _DemoStrips
{
  GObject parent_instance;
  GArray *strips;
};

static GType
strips_get_item_type (GListModel *model G_GNUC_UNUSED)
{
  return G_TYPE_OBJECT;
}

static guint
strips_get_n_items (GListModel *model)
{
  return DEMO_STRIPS (model)->strips->len;
}

static gpointer
strips_get_item (GListModel *model,
                 guint       position)
{
  return position < DEMO_STRIPS (model)->strips->len ? g_object_new (G_TYPE_OBJECT, NULL) : NULL;
}

static void
strips_list_model_init (GListModelInterface *iface)
{
  iface->get_item_type = strips_get_item_type;
  iface->get_n_items = strips_get_n_items;
  iface->get_item = strips_get_item;
}

static void
strips_get_section (GtkSectionModel *model,
                    guint            position,
                    guint           *out_start,
                    guint           *out_end)
{
  GArray *a = DEMO_STRIPS (model)->strips;
  guint   start = position, end = position + 1;

  if (position >= a->len) {
    *out_start = a->len;
    *out_end = G_MAXUINT;
    return;
  }
  while (start > 0 && g_array_index (a, Strip, start - 1).month == g_array_index (a, Strip, position).month)
    start--;
  while (end < a->len && g_array_index (a, Strip, end).month == g_array_index (a, Strip, position).month)
    end++;
  *out_start = start;
  *out_end = end;
}

static void
strips_section_model_init (GtkSectionModelInterface *iface)
{
  iface->get_section = strips_get_section;
}

G_DEFINE_FINAL_TYPE_WITH_CODE (DemoStrips, demo_strips, G_TYPE_OBJECT, G_IMPLEMENT_INTERFACE (G_TYPE_LIST_MODEL, strips_list_model_init) G_IMPLEMENT_INTERFACE (GTK_TYPE_SECTION_MODEL, strips_section_model_init))

static void
demo_strips_finalize (GObject *object)
{
  g_array_unref (DEMO_STRIPS (object)->strips);
  G_OBJECT_CLASS (demo_strips_parent_class)->finalize (object);
}

static void
demo_strips_class_init (DemoStripsClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = demo_strips_finalize;
}

static void
demo_strips_init (DemoStrips *self)
{
  self->strips = g_array_new (FALSE, FALSE, sizeof (Strip));
}

static void
strips_rebuild (DemoStrips *self,
                GArray     *visible)
{
  guint old = self->strips->len, i = 0;

  g_array_set_size (self->strips, 0);
  while (i < visible->len) {
    guint month = photo_month[g_array_index (visible, int, i)], j = i;

    while (j < visible->len && photo_month[g_array_index (visible, int, j)] == month)
      j++;
    for (guint k = i; k < j; k += PER_ROW) {
      Strip s = { month, k, MIN (PER_ROW, j - k) };

      g_array_append_val (self->strips, s);
    }
    i = j;
  }
  g_list_model_items_changed (G_LIST_MODEL (self), 0, old, self->strips->len);
  gtk_section_model_sections_changed (GTK_SECTION_MODEL (self), 0, self->strips->len);
}

static char *
month_label (guint month)
{
  guint total = 2026 * 12 + 10 - month;
  g_autoptr (GDateTime) date = g_date_time_new_local (total / 12, total % 12 + 1, 1, 0, 0, 0);

  return g_date_time_format (date, "%B %Y");
}

/* ---- the page ---- */

struct _DemoPhotos
{
  AdwNavigationPage parent_instance;

  gboolean mouse_drag;

  GtkWidget       *holder, *scroller, *pinned, *list;
  AdwToastOverlay *toasts;
  GtkWidget       *title_stack, *count, *cancel_button, *delete_button;
  GtkWidget       *header, *window_title;
  DemoLargeTitle  *large_title;
  DemoStrips      *strips;
  GArray          *visible;

  gboolean deleted[N_PHOTOS], selected[N_PHOTOS];
  guint    n_selected;
  gboolean selecting, long_pressed;
  GArray  *undo;

  PrielMediaViewer *viewer;
  GListStore       *photos;
};

G_DEFINE_FINAL_TYPE (DemoPhotos, demo_photos, ADW_TYPE_NAVIGATION_PAGE)

/* ---- the scroller ---- */

static GtkWidget *
scroller_new (gboolean mouse_drag)
{
  GtkWidget *scroller;

  scroller = priel_scroll_view_new ();
  priel_scroll_view_set_hscrollbar_policy (PRIEL_SCROLL_VIEW (scroller), GTK_POLICY_NEVER);
  priel_scroll_view_set_vscrollbar_policy (PRIEL_SCROLL_VIEW (scroller), GTK_POLICY_AUTOMATIC);
  priel_scroll_view_set_allow_mouse_drag (PRIEL_SCROLL_VIEW (scroller), mouse_drag);
  gtk_widget_set_vexpand (scroller, TRUE);

  return scroller;
}

static void
scroller_set_child (GtkWidget *scroller,
                    GtkWidget *child)
{
  priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (scroller), child);
}

static GtkAdjustment *
scroller_vadjustment (GtkWidget *scroller)
{
  return priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (scroller));
}

static void
rebuild_scroller (DemoPhotos *self)
{
  if (self->scroller) {
    scroller_set_child (self->scroller, NULL);
    gtk_box_remove (GTK_BOX (self->holder), self->scroller);
  }
  self->scroller = scroller_new (self->mouse_drag);
  scroller_set_child (self->scroller, self->pinned);
  gtk_box_append (GTK_BOX (self->holder), self->scroller);
  demo_large_title_set_scroller (self->large_title, self->scroller);
}

void
demo_photos_set_mouse_drag (DemoPhotos *self,
                            gboolean    mouse_drag)
{
  if (self->scroller && self->mouse_drag == mouse_drag)
    return;
  self->mouse_drag = mouse_drag;
  rebuild_scroller (self);
}

/* ---- the tiles ---- */

static guint
tile_position (GtkWidget *tile)
{
  return GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (tile), "demo-pos"));
}

static void
tile_update (DemoPhotos *self,
             GtkWidget  *tile)
{
  guint        p = tile_position (tile);
  DemoPicture *picture = g_object_get_data (G_OBJECT (tile), "demo-picture");
  GtkWidget   *check = g_object_get_data (G_OBJECT (tile), "demo-check");

  gtk_widget_set_can_target (tile, p != 0);
  if (!p || p > self->visible->len) {
    demo_picture_set (picture, -1, FALSE);
    gtk_widget_set_visible (check, FALSE);
    return;
  }
  {
    int              photo = g_array_index (self->visible, int, p - 1);
    g_autofree char *label = g_strdup_printf (_ ("Photo %d"), photo + 1);

    demo_picture_set (picture, photo, self->selected[photo]);
    gtk_check_button_set_active (GTK_CHECK_BUTTON (check), self->selected[photo]);
    gtk_widget_set_visible (check, self->selecting);
    gtk_accessible_update_property (GTK_ACCESSIBLE (picture), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  }
}

static void
walk_tiles (DemoPhotos *self,
            GtkWidget  *widget)
{
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c)) {
    if (g_object_get_data (G_OBJECT (c), "demo-tile"))
      tile_update (self, c);
    else
      walk_tiles (self, c);
  }
}

static GtkWidget *
find_tile (GtkWidget *widget,
           guint      position)
{
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c)) {
    GtkWidget *found;

    if (g_object_get_data (G_OBJECT (c), "demo-tile")) {
      if (tile_position (c) == position + 1 && gtk_widget_get_mapped (c))
        return c;
      continue;
    }
    found = find_tile (c, position);
    if (found)
      return found;
  }

  return NULL;
}

GtkWidget *
demo_photos_get_tile (DemoPhotos *self,
                      guint       photo)
{
  return find_tile (self->list, photo);
}

/* ---- selection mode ---- */

static void
update_selection_ui (DemoPhotos *self)
{
  g_autofree char *text = g_strdup_printf (ngettext ("%d selected", "%d selected", self->n_selected), self->n_selected);

  gtk_stack_set_visible_child_name (GTK_STACK (self->title_stack), self->selecting ? "count" : "title");
  gtk_label_set_label (GTK_LABEL (self->count), self->n_selected ? text : _ ("Select Photos"));
  gtk_widget_set_visible (self->cancel_button, self->selecting);
  gtk_widget_set_visible (self->delete_button, self->selecting);
  gtk_widget_set_sensitive (self->delete_button, self->n_selected > 0);
  walk_tiles (self, self->list);
}

static void
end_selection (DemoPhotos *self)
{
  memset (self->selected, 0, sizeof self->selected);
  self->n_selected = 0;
  self->selecting = FALSE;
  update_selection_ui (self);
}

static void
toggle_selected (DemoPhotos *self,
                 int         photo)
{
  self->selected[photo] = !self->selected[photo];
  self->n_selected += self->selected[photo] ? 1 : -1;
  update_selection_ui (self);
}

static void
cancel_cb (GtkButton *button G_GNUC_UNUSED,
           DemoPhotos       *self)
{
  end_selection (self);
}

static void
rebuild_visible (DemoPhotos *self)
{
  g_array_set_size (self->visible, 0);
  for (int i = 0; i < N_PHOTOS; i++)
    if (!self->deleted[i])
      g_array_append_val (self->visible, i);
  if (self->strips)
    strips_rebuild (self->strips, self->visible);
  if (self->photos) {
    g_autoptr (GPtrArray) items = g_ptr_array_new_with_free_func (g_object_unref);

    for (guint i = 0; i < self->visible->len; i++) {
      GObject *item = g_object_new (G_TYPE_OBJECT, NULL);

      g_object_set_data (item, "photo", GINT_TO_POINTER (g_array_index (self->visible, int, i)));
      g_ptr_array_add (items, item);
    }
    g_list_store_splice (self->photos, 0, g_list_model_get_n_items (G_LIST_MODEL (self->photos)), items->pdata, items->len);
  }
}

static void
undo_cb (AdwToast *toast G_GNUC_UNUSED,
         DemoPhotos     *self)
{
  for (guint i = 0; i < self->undo->len; i++)
    self->deleted[g_array_index (self->undo, int, i)] = FALSE;
  g_array_set_size (self->undo, 0);
  rebuild_visible (self);
}

static void
delete_cb (GtkButton *button G_GNUC_UNUSED,
           DemoPhotos       *self)
{
  guint            n = self->n_selected;
  AdwToast        *toast;
  g_autofree char *title = g_strdup_printf (ngettext ("%d photo deleted", "%d photos deleted", n), n);

  g_array_set_size (self->undo, 0);
  for (int i = 0; i < N_PHOTOS; i++)
    if (self->selected[i]) {
      self->deleted[i] = TRUE;
      g_array_append_val (self->undo, i);
    }
  end_selection (self);
  rebuild_visible (self);
  toast = adw_toast_new (title);
  adw_toast_set_button_label (toast, _ ("Undo"));
  g_signal_connect (toast, "button-clicked", G_CALLBACK (undo_cb), self);
  adw_toast_overlay_add_toast (self->toasts, toast);
}

/* ---- the viewer ---- */

static gboolean
viewer_tile_rect (guint            position,
                  graphene_rect_t *rect,
                  gpointer         data)
{
  DemoPhotos     *self = data;
  GtkWidget      *tile = find_tile (self->list, position);
  graphene_rect_t area;

  if (!tile || !gtk_widget_compute_bounds (tile, GTK_WIDGET (self->viewer), rect))
    return FALSE;
  graphene_rect_init (&area, 0, 0, gtk_widget_get_width (GTK_WIDGET (self->viewer)), gtk_widget_get_height (GTK_WIDGET (self->viewer)));

  return graphene_rect_intersection (rect, &area, NULL);
}

static GtkWidget *
viewer_create_item (gpointer      item,
                    gpointer data G_GNUC_UNUSED)
{
  DemoBigPicture *picture = g_object_new (DEMO_TYPE_BIG_PICTURE, NULL);

  picture->photo = GPOINTER_TO_INT (g_object_get_data (item, "photo"));

  return GTK_WIDGET (picture);
}

static void
viewer_closed_cb (PrielMediaViewer *viewer G_GNUC_UNUSED,
                  DemoPhotos              *self)
{
  adw_navigation_page_set_can_pop (ADW_NAVIGATION_PAGE (self), TRUE);
}

static void
open_viewer (DemoPhotos *self,
             guint       position)
{
  adw_navigation_page_set_can_pop (ADW_NAVIGATION_PAGE (self), FALSE);
  priel_media_viewer_open_at (self->viewer, position);
}

void
demo_photos_pinch (DemoPhotos *self,
                   double      scale)
{
  double x = gtk_widget_get_width (GTK_WIDGET (self->viewer)) / 2.0, y = gtk_widget_get_height (GTK_WIDGET (self->viewer)) / 2.0;

  priel_media_viewer_pinch_begin (self->viewer, x, y);
  priel_media_viewer_pinch_scale (self->viewer, scale, x, y);
  priel_media_viewer_pinch_end (self->viewer);
}

/* ---- the list ---- */

static void
tile_pressed_cb (GtkGestureClick *gesture G_GNUC_UNUSED,
                 int n_press              G_GNUC_UNUSED,
                 double x                 G_GNUC_UNUSED,
                 double y                 G_GNUC_UNUSED,
                 DemoPhotos              *self)
{
  self->long_pressed = FALSE;
}

static void
tile_released_cb (GtkGestureClick *gesture,
                  int n_press      G_GNUC_UNUSED,
                  double x         G_GNUC_UNUSED,
                  double y         G_GNUC_UNUSED,
                  DemoPhotos      *self)
{
  GtkWidget *tile = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));
  guint      p = tile_position (tile);

  if (self->long_pressed) {
    self->long_pressed = FALSE;
    return;
  }
  if (!p || p > self->visible->len)
    return;
  if (self->selecting)
    toggle_selected (self, g_array_index (self->visible, int, p - 1));
  else
    open_viewer (self, p - 1);
}

static void
tile_long_pressed_cb (GtkGestureLongPress *gesture,
                      double x             G_GNUC_UNUSED,
                      double y             G_GNUC_UNUSED,
                      DemoPhotos          *self)
{
  GtkWidget *tile = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (gesture));
  guint      p = tile_position (tile);

  if (self->selecting || !p || p > self->visible->len)
    return;
  if (demo_haptics_is_touch (GTK_GESTURE (gesture)))
    demo_haptics_fire (EBB_HAPTIC_LONG_PRESS);
  self->long_pressed = TRUE;
  self->selecting = TRUE;
  toggle_selected (self, g_array_index (self->visible, int, p - 1));
}

static GtkWidget *
tile_new (DemoPhotos *self)
{
  GtkWidget  *overlay = gtk_overlay_new (), *picture = g_object_new (DEMO_TYPE_PICTURE, NULL), *check = gtk_check_button_new ();
  GtkGesture *click = gtk_gesture_click_new (), *press = gtk_gesture_long_press_new ();

  gtk_overlay_set_child (GTK_OVERLAY (overlay), picture);
  gtk_widget_add_css_class (check, "selection-mode");
  gtk_widget_set_halign (check, GTK_ALIGN_START);
  gtk_widget_set_valign (check, GTK_ALIGN_START);
  gtk_widget_set_margin_start (check, 6);
  gtk_widget_set_margin_top (check, 6);
  gtk_widget_set_can_target (check, FALSE);
  gtk_widget_set_can_focus (check, FALSE);
  gtk_widget_set_visible (check, FALSE);
  gtk_overlay_add_overlay (GTK_OVERLAY (overlay), check);
  g_object_set_data (G_OBJECT (overlay), "demo-tile", GINT_TO_POINTER (1));
  g_object_set_data (G_OBJECT (overlay), "demo-picture", picture);
  g_object_set_data (G_OBJECT (overlay), "demo-check", check);
  g_signal_connect (click, "pressed", G_CALLBACK (tile_pressed_cb), self);
  g_signal_connect (click, "released", G_CALLBACK (tile_released_cb), self);
  g_signal_connect (press, "pressed", G_CALLBACK (tile_long_pressed_cb), self);
  gtk_widget_add_controller (overlay, GTK_EVENT_CONTROLLER (click));
  gtk_widget_add_controller (overlay, GTK_EVENT_CONTROLLER (press));
  gtk_widget_set_hexpand (overlay, TRUE);
  gtk_widget_add_css_class (overlay, "priel-tile");

  return overlay;
}

static void
row_setup_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
              GtkListItem                      *item,
              DemoPhotos                       *self)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 2);

  gtk_box_set_homogeneous (GTK_BOX (box), TRUE);
  gtk_widget_set_margin_bottom (box, 2);
  for (guint i = 0; i < PER_ROW; i++)
    gtk_box_append (GTK_BOX (box), tile_new (self));
  gtk_list_item_set_child (item, box);
  gtk_list_item_set_activatable (item, FALSE);
  gtk_list_item_set_focusable (item, FALSE);
}

static void
row_bind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
             GtkListItem                      *item,
             DemoPhotos                       *self)
{
  Strip      s = g_array_index (self->strips->strips, Strip, gtk_list_item_get_position (item));
  GtkWidget *tile = gtk_widget_get_first_child (gtk_list_item_get_child (item));

  for (guint i = 0; i < PER_ROW; i++, tile = gtk_widget_get_next_sibling (tile)) {
    g_object_set_data (G_OBJECT (tile), "demo-pos", GUINT_TO_POINTER (i < s.count ? s.start + i + 1 : 0));
    tile_update (self, tile);
  }
}

static void
header_setup_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
                 GtkListHeader                    *header,
                 gpointer data                     G_GNUC_UNUSED)
{
  GtkWidget *label = gtk_label_new (NULL);

  gtk_widget_add_css_class (label, "heading");
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_widget_set_margin_start (label, 12);
  gtk_widget_set_margin_end (label, 12);
  gtk_widget_set_margin_top (label, 12);
  gtk_widget_set_margin_bottom (label, 6);
  gtk_list_header_set_child (header, demo_large_title_header_new (_ ("Photos"), label));
}

static void
header_bind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
                GtkListHeader                    *header,
                DemoPhotos                       *self)
{
  guint            start = gtk_list_header_get_start (header);
  g_autofree char *text = month_label (g_array_index (self->strips->strips, Strip, start).month);

  gtk_label_set_label (GTK_LABEL (g_object_get_data (G_OBJECT (gtk_list_header_get_child (header)), "heading")), text);
  demo_large_title_header_bind (self->large_title, header);
}

static void
header_unbind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
                  GtkListHeader                    *header,
                  DemoPhotos                       *self)
{
  demo_large_title_header_unbind (self->large_title, header);
}

/* ---- construction ---- */

static void
demo_photos_dispose (GObject *object)
{
  DemoPhotos *self = DEMO_PHOTOS (object);

  /* The tracker belongs to the bar title and goes with it; a list header that unbinds later has none. */
  self->large_title = NULL;
  g_clear_object (&self->photos);
  g_clear_object (&self->pinned);
  g_clear_object (&self->strips);
  g_clear_pointer (&self->visible, g_array_unref);
  g_clear_pointer (&self->undo, g_array_unref);
  G_OBJECT_CLASS (demo_photos_parent_class)->dispose (object);
}

static void
demo_photos_class_init (DemoPhotosClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = demo_photos_dispose;
}

static void
demo_photos_init (DemoPhotos *self)
{
  GtkWidget          *outer, *toolbar, *header;
  GtkListItemFactory *rows = gtk_signal_list_item_factory_new (), *headers = gtk_signal_list_item_factory_new ();

  init_months ();
  self->visible = g_array_new (FALSE, FALSE, sizeof (int));
  self->undo = g_array_new (FALSE, FALSE, sizeof (int));
  self->strips = g_object_new (DEMO_TYPE_STRIPS, NULL);
  rebuild_visible (self);
  strips_rebuild (self->strips, self->visible);

  g_signal_connect (rows, "setup", G_CALLBACK (row_setup_cb), self);
  g_signal_connect (rows, "bind", G_CALLBACK (row_bind_cb), self);
  g_signal_connect (headers, "setup", G_CALLBACK (header_setup_cb), NULL);
  g_signal_connect (headers, "bind", G_CALLBACK (header_bind_cb), self);
  g_signal_connect (headers, "unbind", G_CALLBACK (header_unbind_cb), self);
  self->list = gtk_list_view_new (GTK_SELECTION_MODEL (gtk_no_selection_new (g_object_ref (G_LIST_MODEL (self->strips)))), rows);
  gtk_list_view_set_header_factory (GTK_LIST_VIEW (self->list), headers);
  g_object_unref (headers);
  gtk_widget_add_css_class (self->list, "photo-grid");
  self->pinned = g_object_ref_sink (priel_pinned_header_new ());
  priel_pinned_header_set_child (PRIEL_PINNED_HEADER (self->pinned), GTK_LIST_VIEW (self->list));

  /* The header bar: the title and, in selection mode, the count. */
  self->title_stack = gtk_stack_new ();
  self->window_title = adw_window_title_new (_ ("Photos"), "");
  gtk_stack_add_named (GTK_STACK (self->title_stack), self->window_title, "title");
  self->count = gtk_label_new (_ ("Select Photos"));
  gtk_widget_add_css_class (self->count, "heading");
  gtk_stack_add_named (GTK_STACK (self->title_stack), self->count, "count");
  self->cancel_button = gtk_button_new_with_label (_ ("Cancel"));
  g_signal_connect (self->cancel_button, "clicked", G_CALLBACK (cancel_cb), self);
  self->delete_button = gtk_button_new_with_label (_ ("Delete"));
  gtk_widget_add_css_class (self->delete_button, "destructive-action");
  g_signal_connect (self->delete_button, "clicked", G_CALLBACK (delete_cb), self);
  header = adw_header_bar_new ();
  adw_header_bar_set_title_widget (ADW_HEADER_BAR (header), self->title_stack);
  adw_header_bar_pack_start (ADW_HEADER_BAR (header), self->cancel_button);
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), self->delete_button);
  self->header = header;
  self->large_title = demo_large_title_new (self->window_title);
  demo_large_title_attach_header (self->large_title, header);
  demo_large_title_attach_list (self->large_title, self->list);
  gtk_widget_set_visible (self->cancel_button, FALSE);
  gtk_widget_set_visible (self->delete_button, FALSE);

  self->holder = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), self->holder);
  self->toasts = ADW_TOAST_OVERLAY (adw_toast_overlay_new ());
  adw_toast_overlay_set_child (self->toasts, toolbar);

  /* The viewer lies over the whole page, the header bar included. */
  self->photos = g_list_store_new (G_TYPE_OBJECT);
  rebuild_visible (self);
  self->viewer = PRIEL_MEDIA_VIEWER (priel_media_viewer_new ());
  priel_media_viewer_bind_model (self->viewer, G_LIST_MODEL (self->photos), viewer_create_item, NULL, NULL);
  priel_media_viewer_set_tile_func (self->viewer, viewer_tile_rect, self, NULL);
  /* The old canvas took a mouse drag too, and the haptics test drags with one. */
  priel_media_viewer_set_allow_mouse_drag (self->viewer, TRUE);
  g_signal_connect (self->viewer, "closed", G_CALLBACK (viewer_closed_cb), self);

  outer = gtk_overlay_new ();
  gtk_overlay_set_child (GTK_OVERLAY (outer), GTK_WIDGET (self->toasts));
  gtk_overlay_add_overlay (GTK_OVERLAY (outer), GTK_WIDGET (self->viewer));

  adw_navigation_page_set_title (ADW_NAVIGATION_PAGE (self), _ ("Photos"));
  adw_navigation_page_set_tag (ADW_NAVIGATION_PAGE (self), "photos");
  adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), outer);
  update_selection_ui (self);
  demo_photos_set_mouse_drag (self, FALSE);
}

DemoPhotos *
demo_photos_new (void)
{
  return g_object_new (DEMO_TYPE_PHOTOS, NULL);
}

void
demo_photos_open_viewer (DemoPhotos *self,
                         guint       position)
{
  if (position < self->visible->len)
    open_viewer (self, position);
}

void
demo_photos_close_viewer (DemoPhotos *self)
{
  priel_media_viewer_close (self->viewer);
}

void
demo_photos_get_parts (DemoPhotos      *self,
                       DemoPhotosParts *parts)
{
  PrielMediaView   view;
  PrielMediaMotion motion;

  parts->scroller = self->scroller;
  parts->vadjustment = scroller_vadjustment (self->scroller);
  parts->viewer = GTK_WIDGET (self->viewer);
  parts->header = self->header;
  parts->title_widget = self->window_title;
  parts->large_title = self->large_title;
  parts->n_photos = self->visible->len;
  parts->n_selected = self->n_selected;
  parts->selecting = self->selecting;
  parts->viewer_open = priel_media_viewer_get_open (self->viewer);
  parts->chrome_visible = priel_media_viewer_get_chrome_visible (self->viewer);
  parts->viewer_index = priel_media_viewer_get_position (self->viewer);
  priel_media_viewer_get_view (self->viewer, &view);
  priel_media_viewer_get_motion (self->viewer, &motion);
  parts->viewer_zoom = view.zoom;
  parts->viewer_settled = !motion.running;
  priel_media_viewer_get_item_rects (self->viewer, &parts->picture, &parts->clip);
}
