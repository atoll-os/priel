/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-media-viewer-private.h"

#include <adwaita.h>
#include <math.h>

#include "ebb-decision.h"
#include "ebb-haptics.h"
#include "ebb-rubber-band.h"
#include "ebb-velocity.h"
#include "priel-adwaita-preset.h"
#include "priel-announce-private.h"
#include "priel-stylesheet-private.h"

#define _(s) g_dgettext ("priel", s)

/**
 * PrielMediaViewer:
 *
 * A full-screen viewer for the items of a list model: one item at a time, taken to the next by a
 * sideways swipe, dismissed by a downward one, zoomed by a pinch.
 *
 * Add it as the overlay child of a [class@Gtk.Overlay] that covers the page it opens over, bind a
 * model and a function that makes a widget for an item, and call
 * [method@Priel.MediaViewer.open_at].
 * Set [method@Priel.MediaViewer.set_tile_func] so that an item grows out of the thumbnail it was
 * opened from, and goes back into it.
 *
 * The viewer reports `::closed` when it is gone. The app then removes it from the overlay or
 * hides it.
 *
 * Every gesture has a key and an action: `viewer.close`, `viewer.previous`, `viewer.next`,
 * `viewer.first`, `viewer.last`, `viewer.zoom-in`, `viewer.zoom-out` and `viewer.zoom-reset`.
 *
 * # CSS nodes
 *
 * ```
 * media-viewer[.chrome-visible]
 * ├── widget.dimming
 * ├── widget.backdrop
 * ├── <item at position − 1>
 * ├── <item at position>
 * ├── <item at position + 1>
 * ╰── widget.chrome
 *     ├── button.osd.circular
 *     ├── label.osd.counter
 *     ├── label.osd.caption
 *     ╰── <chrome>
 * ```
 *
 * The neighbours exist while paging only.
 *
 * # Accessibility
 *
 * `PrielMediaViewer` uses the `GTK_ACCESSIBLE_ROLE_GROUP` role and is modal while it is open. The
 * counter is its accessible description. A change of item and a change of zoom are announced.
 */

/* Adwaita's content spacing, which has no API: the space between two items and the chrome's
 * margins. */
#define PAGE_GAP 12
#define CHROME_MARGIN 12
#define CHROME_GAP 6

/* AdwFloatingSheet's MIN_SCALE: the scale of a picture that is leaving. */
#define DISMISS_MIN_SCALE 0.8

/* Far below a pixel: it keeps a half from falling either way on a float's last digit. */
#define ROUND_SLACK 1e-9

/* The spring's own epsilon: below it two views are the same view. */
#define VIEW_EPSILON 0.001

typedef enum {
  SETTLE_REST,
  SETTLE_LAND,
  SETTLE_CLOSE,
  SETTLE_OPEN,
  SETTLE_ZOOM,
} SettleKind;

struct _PrielMediaViewer
{
  GtkWidget parent_instance;

  GListModel                      *model;
  PrielMediaViewerCreateWidgetFunc create_func;
  gpointer                         create_data;
  GDestroyNotify                   create_free;
  PrielMediaViewerTileFunc         tile_func;
  gpointer                         tile_data;
  GDestroyNotify                   tile_free;

  guint    position;
  gboolean open;
  char    *caption;
  char    *description;

  GtkWidget *dimming;
  GtkWidget *backdrop;
  GtkWidget *chrome;
  GtkWidget *back;
  GtkWidget *zoom_out;
  GtkWidget *zoom_in;
  GtkWidget *counter;
  GtkWidget *caption_label;
  GtkWidget *app_chrome;

  GtkWidget *items[3];

  PrielMediaView  v;
  graphene_rect_t tile;
  gboolean        have_tile;
  gboolean        open_pending;
  guint           open_tick_id;
  gboolean        fading;
  gboolean        modal;
  gboolean        action_enabled[8];
  double          backdrop_alpha;
  double          fade_from;

  gboolean chrome_visible;
  gboolean chrome_before;

  EbbPreset        preset;
  EbbPreset        dismiss_preset;
  EbbSwipeTracker *paging;
  EbbSwipeTracker *dismiss;

  GtkGesture         *probe_drag;
  GtkEventController *probe_scroll;
  GtkEventController *legacy;
  GtkGesture         *pan_drag;
  GtkGesture         *zoom_gesture;
  GtkGesture         *click;
  GtkEventController *wheel;
  GtkEventController *motion;

  gboolean allow_mouse_drag;

  PrielMediaOwner owner;
  EbbDevice       device;
  gboolean        quiet;
  gboolean        ignore_drag;

  PrielMediaView start;
  double         finger;
  double         origin;
  gboolean       origin_pending;
  double         legacy_x;
  double         legacy_origin_x;
  double         pan_ox, pan_oy;
  gboolean       pan_pending;
  EbbVelocity    vel_x, vel_y;

  double   zoom0, pan0_x, pan0_y, f0_x, f0_y;
  gboolean seen_below, seen_above, fired_max, fired_min;
  gboolean pinch_active;

  AdwAnimation    *anim;
  SettleKind       kind;
  PrielMediaView   from, to;
  PrielMediaMotion motion_info;
  guint            land_pos;
  gboolean         announce_zoom;

  guint       haptic_count[EBB_HAPTIC_N_EVENTS];
  EbbHaptics *haptics;

  guint      tap_id;
  GtkWidget *prev_focus;
  double     pointer_x, pointer_y;
  gboolean   have_pointer;

  double   notified_zoom;
  gboolean zin_enabled, zout_enabled;
};

enum {
  PROP_0,
  PROP_MODEL,
  PROP_POSITION,
  PROP_CHROME,
  PROP_CAPTION,
  PROP_ZOOM,
  PROP_ALLOW_MOUSE_DRAG,
  PROP_OPEN,
  N_PROPS,
};

enum {
  SIGNAL_CLOSED,
  SIGNAL_DOUBLE_TAPPED,
  N_SIGNALS,
};

static GParamSpec *props[N_PROPS];
static guint       signals[N_SIGNALS];

static GtkBuildableIface *parent_buildable_iface;

static void priel_media_viewer_buildable_init (GtkBuildableIface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielMediaViewer, priel_media_viewer, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_BUILDABLE, priel_media_viewer_buildable_init))

static void start_settle (PrielMediaViewer *self, const PrielMediaView *to, SettleKind kind, double velocity);
static void update_actions (PrielMediaViewer *self);

/* ---- small helpers ---- */

static double
lerp (double a,
      double b,
      double t)
{
  return a + (b - a) * t;
}

static gboolean
is_rtl (PrielMediaViewer *self)
{
  return gtk_widget_get_direction (GTK_WIDGET (self)) == GTK_TEXT_DIR_RTL;
}

static double
area_w (PrielMediaViewer *self)
{
  return gtk_widget_get_width (GTK_WIDGET (self));
}

static double
area_h (PrielMediaViewer *self)
{
  return gtk_widget_get_height (GTK_WIDGET (self));
}

static guint
n_items (PrielMediaViewer *self)
{
  return self->model ? g_list_model_get_n_items (self->model) : 0;
}

static gboolean
is_zoomed (PrielMediaViewer *self)
{
  return self->v.zoom > 1 + VIEW_EPSILON;
}

static gboolean
reduced_motion (PrielMediaViewer *self)
{
  int value = 0;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-interface-reduced-motion", &value, NULL);
  return value == GTK_REDUCED_MOTION_REDUCE;
}

static void
fire_haptic (PrielMediaViewer *self,
             EbbHapticEvent    event)
{
  if (self->quiet)
    return;

  self->haptic_count[event]++;

  if (!self->haptics) {
    GApplication *app = g_application_get_default ();
    const char   *id = app ? g_application_get_application_id (app) : NULL;

    self->haptics = ebb_haptics_new (id ? id : "eu.jumplink.Priel", priel_adwaita_haptic_names (), NULL);
  }
  ebb_haptics_fire (self->haptics, event);
}

static gboolean
views_equal (const PrielMediaView *a,
             const PrielMediaView *b)
{
  return fabs (a->page - b->page) < 1e-6 && fabs (a->dx - b->dx) < 1e-6 && fabs (a->dy - b->dy) < 1e-6 &&
         fabs (a->reveal - b->reveal) < 1e-6 && fabs (a->hero - b->hero) < 1e-6 &&
         fabs (a->zoom - b->zoom) < 1e-6 && fabs (a->pan_x - b->pan_x) < 1e-6 && fabs (a->pan_y - b->pan_y) < 1e-6;
}

static void
view_lerp (PrielMediaView       *out,
           const PrielMediaView *a,
           const PrielMediaView *b,
           double                t)
{
  out->page = lerp (a->page, b->page, t);
  out->dx = lerp (a->dx, b->dx, t);
  out->dy = lerp (a->dy, b->dy, t);
  out->reveal = lerp (a->reveal, b->reveal, t);
  out->hero = lerp (a->hero, b->hero, t);
  out->zoom = lerp (a->zoom, b->zoom, t);
  out->pan_x = lerp (a->pan_x, b->pan_x, t);
  out->pan_y = lerp (a->pan_y, b->pan_y, t);
}

/* ---- the items ---- */

static GtkWidget *
make_item (PrielMediaViewer *self,
           guint             pos)
{
  GObject   *item;
  GtkWidget *widget;

  if (!self->model || !self->create_func || pos >= n_items (self))
    return NULL;

  item = g_list_model_get_item (self->model, pos);
  widget = self->create_func (item, self->create_data);
  g_clear_object (&item);
  if (!widget)
    return NULL;

  /* The function gives its reference away, floating or not, as a GtkListBox's does. */
  if (g_object_is_floating (widget))
    g_object_ref_sink (widget);
  gtk_widget_set_can_target (widget, FALSE);
  gtk_widget_set_can_focus (widget, FALSE);
  gtk_widget_insert_before (widget, GTK_WIDGET (self), self->chrome);
  g_object_unref (widget);
  return widget;
}

static void
clear_item (PrielMediaViewer *self,
            int               slot)
{
  if (self->items[slot]) {
    gtk_widget_unparent (self->items[slot]);
    self->items[slot] = NULL;
  }
}

static void
clear_neighbours (PrielMediaViewer *self)
{
  clear_item (self, 0);
  clear_item (self, 2);
}

static void
ensure_current (PrielMediaViewer *self)
{
  if (!self->items[1])
    self->items[1] = make_item (self, self->position);
}

static void
ensure_neighbours (PrielMediaViewer *self)
{
  if (!self->open)
    return;
  if (!self->items[0] && self->position > 0)
    self->items[0] = make_item (self, self->position - 1);
  if (!self->items[2] && self->position + 1 < n_items (self))
    self->items[2] = make_item (self, self->position + 1);
}

static void
clear_items (PrielMediaViewer *self)
{
  for (int i = 0; i < 3; i++)
    clear_item (self, i);
}

/* ---- geometry ---- */

/* The item's natural size, as an item with no natural size has none. */
static void
fit_rect (PrielMediaViewer *self,
          GtkWidget        *item,
          graphene_rect_t  *r)
{
  double W = area_w (self), H = area_h (self);
  int    nw = 0, nh = 0;

  if (item) {
    gtk_widget_measure (item, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &nw, NULL, NULL);
    gtk_widget_measure (item, GTK_ORIENTATION_VERTICAL, nw > 0 ? nw : -1, NULL, &nh, NULL, NULL);
  }

  if (nw <= 0 || nh <= 0 || W <= 0 || H <= 0) {
    graphene_rect_init (r, 0, 0, W, H);
  } else {
    double s = MIN (W / nw, H / nh);
    double w = round (nw * s), h = round (nh * s);

    graphene_rect_init (r, round ((W - w) / 2), round ((H - h) / 2), w, h);
  }
}

static void
pan_limits (PrielMediaViewer *self,
            double            zoom,
            double           *mx,
            double           *my)
{
  graphene_rect_t fit;

  fit_rect (self, self->items[1], &fit);
  *mx = MAX (0, (fit.size.width * zoom - area_w (self)) / 2);
  *my = MAX (0, (fit.size.height * zoom - area_h (self)) / 2);
}

/* A value held inside [-limit, limit], and past it through the band of the end of a list. */
static double
resist (PrielMediaViewer *self,
        double            value,
        double            limit,
        double            extent)
{
  double over = fabs (value) - limit;

  if (over <= 0 || extent <= 0)
    return value;
  return (value < 0 ? -1 : 1) * (limit + ebb_rubber_band (self->preset.rubber_band_c * over, 1.0 / extent));
}

/* The value that shows as SHOWN through resist (). */
static double
unresist (PrielMediaViewer *self,
          double            shown,
          double            limit,
          double            extent)
{
  double over = fabs (shown) - limit;

  if (over <= 0 || over >= extent)
    return shown;
  return (shown < 0 ? -1 : 1) * (limit + ebb_rubber_band_inverse (over, 1.0 / extent) / self->preset.rubber_band_c);
}

/* The rect of the item in a slot, and for the current one the clip of the hero. */
static void
slot_rect (PrielMediaViewer *self,
           int               slot,
           graphene_rect_t  *rect,
           graphene_rect_t  *clip,
           gboolean         *has_clip)
{
  double          W = area_w (self), H = area_h (self);
  graphene_rect_t fit;
  double          w, h, cx, cy, page = self->v.page;
  gboolean        rtl = is_rtl (self);
  double          sign = rtl ? -1 : 1;

  if (has_clip)
    *has_clip = FALSE;
  fit_rect (self, self->items[slot], &fit);

  if (slot != 1) {
    double off = page + (slot - 1) * (W + PAGE_GAP);

    w = fit.size.width;
    h = fit.size.height;
    cx = fit.origin.x + w / 2 + sign * off;
    cy = fit.origin.y + h / 2;
  } else {
    double hero = CLAMP (self->v.hero, 0, 1);
    double k = hero >= 1 ? DISMISS_MIN_SCALE + (1 - DISMISS_MIN_SCALE) * CLAMP (self->v.reveal, 0, 1) : 1;
    double fcx = fit.origin.x + fit.size.width / 2 + sign * self->v.pan_x;
    double fcy = fit.origin.y + fit.size.height / 2 + self->v.pan_y;

    w = fit.size.width * self->v.zoom * k;
    h = fit.size.height * self->v.zoom * k;
    cx = fcx;
    cy = fcy;

    if (hero < 1) {
      graphene_rect_t tile = self->have_tile ? self->tile : fit;
      double          c = MAX (tile.size.width / fit.size.width, tile.size.height / fit.size.height);

      w = lerp (fit.size.width * c, w, hero);
      h = lerp (fit.size.height * c, h, hero);
      cx = lerp (tile.origin.x + tile.size.width / 2, fcx, hero);
      cy = lerp (tile.origin.y + tile.size.height / 2, fcy, hero);
      if (clip && has_clip) {
        graphene_rect_init (clip,
                            lerp (tile.origin.x, 0, hero) + self->v.dx * (1 - hero),
                            lerp (tile.origin.y, 0, hero) + self->v.dy * (1 - hero),
                            lerp (tile.size.width, W, hero),
                            lerp (tile.size.height, H, hero));
        *has_clip = TRUE;
      }
    }
    cx += sign * page + self->v.dx;
    cy += self->v.dy;
  }

  /* Whole pixels, with a half going to the start side in the logical direction, so that a picture
   * in RTL is the mirror image of the same picture in LTR. */
  w = MAX (1, round (w));
  h = MAX (1, round (h));
  {
    double lx = floor ((rtl ? W - cx : cx) - w / 2 + 0.5 - ROUND_SLACK);

    graphene_rect_init (rect, rtl ? W - lx - w : lx, floor (cy - h / 2 + 0.5 - ROUND_SLACK), w, h);
  }
}

/* ---- the chrome ---- */

static void
set_chrome_state (PrielMediaViewer *self,
                  gboolean          visible)
{
  self->chrome_visible = visible;
  if (visible)
    gtk_widget_add_css_class (GTK_WIDGET (self), "chrome-visible");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (self), "chrome-visible");
  gtk_widget_set_can_target (self->chrome, visible);
}

static gboolean
at_fit (PrielMediaViewer *self)
{
  return fabs (self->v.zoom - 1) < VIEW_EPSILON;
}

static void
restore_chrome (PrielMediaViewer *self)
{
  if (self->open && self->chrome_before && at_fit (self))
    set_chrome_state (self, TRUE);
}

static void
hide_chrome (PrielMediaViewer *self)
{
  if (self->chrome_visible)
    self->chrome_before = TRUE;
  set_chrome_state (self, FALSE);
}

static void
chrome_measure (GtkWidget *widget          G_GNUC_UNUSED,
                GtkOrientation orientation G_GNUC_UNUSED,
                int for_size               G_GNUC_UNUSED,
                int                       *minimum,
                int                       *natural,
                int                       *minimum_baseline,
                int                       *natural_baseline)
{
  *minimum = *natural = 0;
  *minimum_baseline = *natural_baseline = -1;
}

static void
child_size (GtkWidget *child,
            int        for_width,
            int       *width,
            int       *height)
{
  int w, h;

  gtk_widget_measure (child, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &w, NULL, NULL);
  if (for_width > 0 && w > for_width)
    w = for_width;
  gtk_widget_measure (child, GTK_ORIENTATION_VERTICAL, w, NULL, &h, NULL, NULL);
  *width = w;
  *height = h;
}

static void
place (GtkWidget *chrome G_GNUC_UNUSED,
       GtkWidget        *child,
       int               x,
       int               y,
       int               w,
       int               h,
       gboolean          rtl,
       int               total)
{
  if (!child || !gtk_widget_should_layout (child))
    return;
  gtk_widget_size_allocate (child, &(GtkAllocation){ rtl ? total - x - w : x, y, w, h }, -1);
}

static void
chrome_allocate (GtkWidget   *chrome,
                 int          width,
                 int          height,
                 int baseline G_GNUC_UNUSED)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (gtk_widget_get_parent (chrome));
  gboolean          rtl = gtk_widget_get_direction (chrome) == GTK_TEXT_DIR_RTL;
  int               bw, bh, zw, zh, cw, ch, row, bottom = height - CHROME_MARGIN;

  child_size (self->back, -1, &bw, &bh);
  child_size (self->zoom_in, -1, &zw, &zh);
  row = MAX (bh, zh);

  place (chrome, self->back, CHROME_MARGIN, CHROME_MARGIN + (row - bh) / 2, bw, bh, rtl, width);
  place (chrome, self->zoom_in, width - CHROME_MARGIN - zw, CHROME_MARGIN + (row - zh) / 2, zw, zh, rtl, width);
  place (chrome, self->zoom_out, width - CHROME_MARGIN - zw - CHROME_GAP - zw, CHROME_MARGIN + (row - zh) / 2, zw, zh, rtl, width);

  child_size (self->counter, width, &cw, &ch);
  place (chrome, self->counter, (width - cw + 1) / 2, CHROME_MARGIN + (row - ch) / 2, cw, ch, FALSE, width);

  if (self->app_chrome && gtk_widget_should_layout (self->app_chrome)) {
    int aw = MAX (1, width - 2 * CHROME_MARGIN), ah;

    gtk_widget_measure (self->app_chrome, GTK_ORIENTATION_VERTICAL, aw, NULL, &ah, NULL, NULL);
    place (chrome, self->app_chrome, CHROME_MARGIN, bottom - ah, aw, ah, rtl, width);
    bottom -= ah + CHROME_MARGIN;
  }

  if (self->caption && gtk_widget_should_layout (self->caption_label)) {
    int kw, kh;

    child_size (self->caption_label, MAX (1, width - 2 * CHROME_MARGIN), &kw, &kh);
    /* Centred is centred in both directions, and a half pixel goes to the end side as in GtkWidget's
     * own halign. */
    place (chrome, self->caption_label, (width - kw + 1) / 2, bottom - kh, kw, kh, FALSE, width);
  }
}

/* ---- the view ---- */

static void
apply_view (PrielMediaViewer *self)
{
  double opacity = 1;

  self->backdrop_alpha = CLAMP (self->v.reveal, 0, 1);

  if (self->fading && self->fade_from > 0)
    opacity = CLAMP (self->v.reveal / self->fade_from, 0, 1);
  if (self->items[1])
    gtk_widget_set_opacity (self->items[1], opacity);

  if (self->v.page != 0 && self->open)
    ensure_neighbours (self);

  gtk_widget_queue_allocate (GTK_WIDGET (self));
  gtk_widget_queue_draw (GTK_WIDGET (self));

  if (fabs (self->v.zoom - self->notified_zoom) > 1e-9) {
    self->notified_zoom = self->v.zoom;
    g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ZOOM]);
  }
  if ((self->v.zoom < self->preset.zoom_max - VIEW_EPSILON) != self->zin_enabled ||
      (self->v.zoom > 1 + VIEW_EPSILON) != self->zout_enabled)
    update_actions (self);
}

static void
rest_view (PrielMediaViewer *self,
           PrielMediaView   *view)
{
  double mx, my;

  *view = self->v;
  view->page = 0;
  view->dx = 0;
  view->dy = 0;
  view->reveal = 1;
  view->hero = 1;
  if (fabs (view->zoom - 1) < VIEW_EPSILON) {
    view->zoom = 1;
    view->pan_x = view->pan_y = 0;
  } else {
    pan_limits (self, view->zoom, &mx, &my);
    view->pan_x = CLAMP (view->pan_x, -mx, mx);
    view->pan_y = CLAMP (view->pan_y, -my, my);
  }
}

static void
stop_animation (PrielMediaViewer *self)
{
  if (self->anim) {
    adw_animation_pause (self->anim);
    g_clear_object (&self->anim);
  }
  if (self->open_tick_id)
    gtk_widget_remove_tick_callback (GTK_WIDGET (self), self->open_tick_id);
  self->open_tick_id = 0;
  self->open_pending = FALSE;
  self->motion_info.running = FALSE;
}

static void
announce_position (PrielMediaViewer *self)
{
  g_autofree char *message = g_strdup_printf (_ ("%u of %u"), self->position + 1, n_items (self));

  priel_announce (GTK_ACCESSIBLE (self), message, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
}

static void
announce_zoom (PrielMediaViewer *self)
{
  g_autofree char *message = g_strdup_printf (_ ("Zoom %d %%"), (int) round (self->v.zoom * 100));

  priel_announce (GTK_ACCESSIBLE (self), message, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
}

static void
update_counter (PrielMediaViewer *self)
{
  g_autofree char *text = g_strdup_printf (_ ("%u of %u"), self->position + 1, n_items (self));

  gtk_label_set_label (GTK_LABEL (self->counter), text);
  g_free (self->description);
  self->description = g_steal_pointer (&text);
  gtk_accessible_update_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, self->description, -1);
}

static void
update_actions (PrielMediaViewer *self)
{
  guint    n = n_items (self);
  gboolean open = self->open;

  self->zin_enabled = self->v.zoom < self->preset.zoom_max - VIEW_EPSILON;
  self->zout_enabled = self->v.zoom > 1 + VIEW_EPSILON;

  const struct
  {
    const char *name;
    gboolean    enabled;
  } states[] = {
    { "viewer.close", TRUE },
    { "viewer.previous", open && self->position > 0 },
    { "viewer.first", open && self->position > 0 },
    { "viewer.next", open && self->position + 1 < n },
    { "viewer.last", open && self->position + 1 < n },
    { "viewer.zoom-in", open && self->zin_enabled },
    { "viewer.zoom-out", open && self->zout_enabled },
    { "viewer.zoom-reset", open && self->zout_enabled },
  };

  for (guint i = 0; i < G_N_ELEMENTS (states); i++) {
    gtk_widget_action_set_enabled (GTK_WIDGET (self), states[i].name, states[i].enabled);
    self->action_enabled[i] = states[i].enabled;
  }
}

static void
refresh_tile (PrielMediaViewer *self)
{
  graphene_rect_t rect;

  /* Without a size the app has nothing to measure its tile against. */
  self->have_tile = self->tile_func && area_w (self) > 0 && self->tile_func (self->position, &rect, self->tile_data);
  if (self->have_tile)
    self->tile = rect;
}

/* The item that shows has changed: a new view, a new item, nothing in flight. */
static void
show_position (PrielMediaViewer *self,
               guint             position)
{
  clear_items (self);
  self->position = position;
  self->v = (PrielMediaView){ 0, 0, 0, 1, 1, 1, 0, 0 };
  self->fading = FALSE;
  ensure_current (self);
  update_counter (self);
  update_actions (self);
  apply_view (self);
}

/* M18: everything stops within the frame. */
static void
drop (PrielMediaViewer *self)
{
  stop_animation (self);
  self->owner = PRIEL_MEDIA_OWNER_NONE;
  self->pinch_active = FALSE;
  self->ignore_drag = TRUE;
  if (self->open) {
    show_position (self, MIN (self->position, n_items (self) ? n_items (self) - 1 : 0));
    restore_chrome (self);
  }
}

/* ---- the end of a settle ---- */

static gboolean
focus_within (PrielMediaViewer *self,
              GtkRoot          *root)
{
  GtkWidget *focus = gtk_root_get_focus (root);

  return focus && (focus == GTK_WIDGET (self) || gtk_widget_is_ancestor (focus, GTK_WIDGET (self)));
}

/* The app may let go of the viewer in a handler of either signal. */
static void
finish_close (PrielMediaViewer *self)
{
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (self));

  g_object_ref (self);

  self->open = FALSE;
  self->fading = FALSE;
  self->owner = PRIEL_MEDIA_OWNER_NONE;
  clear_items (self);
  set_chrome_state (self, FALSE);
  gtk_widget_set_can_target (GTK_WIDGET (self), FALSE);
  self->v = (PrielMediaView){ 0, 0, 0, 0, 0, 1, 0, 0 };
  self->modal = FALSE;
  gtk_accessible_update_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_MODAL, FALSE, -1);
  update_actions (self);
  apply_view (self);

  if (self->prev_focus && gtk_widget_get_root (self->prev_focus))
    gtk_widget_grab_focus (self->prev_focus);
  g_clear_weak_pointer (&self->prev_focus);
  /* Closed, it covers nothing and is no stop for the focus. */
  if (root && focus_within (self, root))
    gtk_root_set_focus (root, NULL);
  gtk_widget_set_can_focus (GTK_WIDGET (self), FALSE);

  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_OPEN]);
  g_signal_emit (self, signals[SIGNAL_CLOSED], 0);

  g_object_unref (self);
}

/* Closes with no motion: there is nothing left to show. */
static void
close_now (PrielMediaViewer *self)
{
  stop_animation (self);
  self->pinch_active = FALSE;
  finish_close (self);
}

static void
finish_land (PrielMediaViewer *self)
{
  int        from = self->land_pos > self->position ? 2 : 0;
  guint      pos = self->land_pos;
  GtkWidget *keep;

  ensure_neighbours (self);
  keep = self->items[from];
  self->items[from] = NULL;
  clear_item (self, 1);
  clear_neighbours (self);
  self->items[1] = keep;
  self->position = pos;
  if (!self->items[1])
    ensure_current (self);

  self->v = (PrielMediaView){ 0, 0, 0, 1, 1, 1, 0, 0 };
  update_counter (self);
  update_actions (self);
  apply_view (self);
  restore_chrome (self);
  announce_position (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_POSITION]);
}

static void
finish_settle (PrielMediaViewer *self)
{
  SettleKind kind = self->kind;
  gboolean   zoom = self->announce_zoom;

  g_clear_object (&self->anim);
  self->motion_info.running = FALSE;
  self->v = self->to;
  apply_view (self);

  switch (kind) {
  case SETTLE_LAND:
    finish_land (self);
    break;
  case SETTLE_CLOSE:
    finish_close (self);
    break;
  case SETTLE_OPEN:
    self->fading = FALSE;
    apply_view (self);
    restore_chrome (self);
    break;
  case SETTLE_ZOOM:
    clear_neighbours (self);
    if (zoom)
      announce_zoom (self);
    break;
  case SETTLE_REST:
  default:
    clear_neighbours (self);
    restore_chrome (self);
    break;
  }
}

/* A key does not wait for a settle: it shows its end at once. FALSE when the viewer closed with it;
 * then it may be gone. */
static gboolean
skip_settle (PrielMediaViewer *self)
{
  gboolean open;

  g_object_ref (self);
  if (self->open_pending) {
    stop_animation (self);
    finish_settle (self);
  } else if (self->anim) {
    adw_animation_skip (self->anim);
  }
  open = self->open;
  g_object_unref (self);
  return open;
}

static void
progress_cb (double   value,
             gpointer user_data)
{
  PrielMediaViewer *self = user_data;

  view_lerp (&self->v, &self->from, &self->to, value);
  apply_view (self);
}

static void
spring_done_cb (AdwAnimation *animation G_GNUC_UNUSED,
                PrielMediaViewer       *self)
{
  finish_settle (self);
}

/* velocity is in progress per second. */
static void
start_settle (PrielMediaViewer     *self,
              const PrielMediaView *to,
              SettleKind            kind,
              double                velocity)
{
  stop_animation (self);
  self->from = self->v;
  self->to = *to;
  self->kind = kind;
  self->motion_info = (PrielMediaMotion){ .running = TRUE, .value_from = 0, .value_to = 1, .initial_velocity = velocity, .damping = 1, .mass = 1, .stiffness = 1000, .epsilon = 0.001, .clamp = TRUE };

  /* An app can show the viewer and open it in one go. The tile and the way out of it need a size. */
  if (kind == SETTLE_OPEN && gtk_widget_get_root (GTK_WIDGET (self)) &&
      (!gtk_widget_get_mapped (GTK_WIDGET (self)) || area_w (self) == 0)) {
    self->open_pending = TRUE;
    return;
  }

  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || area_w (self) == 0 || views_equal (&self->from, &self->to)) {
    finish_settle (self);
    return;
  }

  self->anim = adw_spring_animation_new (GTK_WIDGET (self), 0, 1, adw_spring_params_new (1, 1, 1000),
                                         adw_callback_animation_target_new (progress_cb, self, NULL));
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (self->anim), TRUE);
  adw_spring_animation_set_initial_velocity (ADW_SPRING_ANIMATION (self->anim), velocity);
  self->motion_info.epsilon = adw_spring_animation_get_epsilon (ADW_SPRING_ANIMATION (self->anim));
  g_signal_connect (self->anim, "done", G_CALLBACK (spring_done_cb), self);
  {
    AdwAnimation *anim = g_object_ref (self->anim);

    adw_animation_play (anim);
    g_object_unref (anim);
  }
}

/* The progress velocity of an axis velocity (px/s) along a travel from FROM to TO, over DISTANCE. */
static double
progress_velocity (double velocity,
                   double from,
                   double to,
                   double distance)
{
  if (distance <= 0)
    return 0;
  return velocity * (to > from ? 1 : (to < from ? -1 : 0)) / distance;
}

/* The axis velocity in px/s of a release, whatever the device. */
static double
px_velocity (PrielMediaViewer *self,
             double            velocity,
             double            extent,
             EbbDevice         device)
{
  if (device == EBB_DEVICE_TOUCHPAD)
    return velocity / self->preset.touchpad_base_distance * extent;
  return velocity;
}

static void
note_release_velocity (PrielMediaViewer *self,
                       double            progress_vel,
                       double            distance)
{
  double *handed = g_new (double, 1);

  *handed = progress_vel * distance;
  g_object_set_data_full (G_OBJECT (self), "priel-release-velocity", handed, g_free);
}

/* ---- the claim ---- */

static void
catch_settle (PrielMediaViewer *self)
{
  /* M16: the spring stops where it is, and the gesture's origin is the view it finds. A close is
   * given up. */
  if (self->anim || self->motion_info.running) {
    stop_animation (self);
    if (self->kind == SETTLE_CLOSE || self->kind == SETTLE_OPEN)
      self->fading = FALSE;
    apply_view (self);
  }
}

/* Whether a finger that is FINGER px along the logical axis is past the first or the last item. */
static gboolean
past_an_end (PrielMediaViewer *self,
             double            finger)
{
  return (finger > 0 && self->position == 0) || (finger < 0 && self->position + 1 >= n_items (self));
}

/* The page that shows for that finger. */
static double
page_for (PrielMediaViewer *self,
          double            finger)
{
  return past_an_end (self, finger) ? resist (self, finger, 0, area_w (self)) : finger;
}

/* And the finger for a page that shows. */
static double
finger_for (PrielMediaViewer *self,
            double            page)
{
  return past_an_end (self, page) ? unresist (self, page, 0, area_w (self)) : page;
}

void
priel_media_viewer_claim (PrielMediaViewer *self,
                          PrielMediaOwner   owner,
                          EbbDevice         device)
{
  catch_settle (self);
  hide_chrome (self);
  self->owner = owner;
  self->device = device;
  self->start = self->v;
  self->finger = 0;
  /* The origin is where the finger would have to be for what shows, or its first movement would put
   * a view caught in the band through the band once more. */
  if (owner == PRIEL_MEDIA_OWNER_PAGING) {
    self->start.page = finger_for (self, self->v.page);
  } else if (owner == PRIEL_MEDIA_OWNER_PAN) {
    double mx, my;

    pan_limits (self, self->v.zoom, &mx, &my);
    self->start.pan_x = CLAMP (self->v.pan_x, -mx, mx);
    self->start.page = finger_for (self, self->v.page + self->v.pan_x - self->start.pan_x);
    self->start.pan_y = unresist (self, self->v.pan_y, my, area_h (self));
  }
  if (owner == PRIEL_MEDIA_OWNER_PAGING || owner == PRIEL_MEDIA_OWNER_PAN)
    ensure_neighbours (self);
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

void
priel_media_viewer_move (PrielMediaViewer *self,
                         double            tx,
                         double            ty)
{
  double lx = is_rtl (self) ? -tx : tx;

  switch (self->owner) {
  case PRIEL_MEDIA_OWNER_PAGING:
    self->finger = self->start.page + lx;
    self->v.page = page_for (self, self->finger);
    break;
  case PRIEL_MEDIA_OWNER_DISMISS:
    self->v.dx = self->start.dx + tx;
    self->v.dy = MAX (0, self->start.dy + ty);
    self->v.reveal = 1 - MIN (1, self->v.dy / self->preset.dismiss_fade_px);
    break;
  case PRIEL_MEDIA_OWNER_PAN: {
    double mx, my, target_x;

    pan_limits (self, self->v.zoom, &mx, &my);
    target_x = self->start.pan_x + self->start.page + lx;
    self->v.pan_x = CLAMP (target_x, -mx, mx);
    self->finger = target_x - self->v.pan_x;
    self->v.page = page_for (self, self->finger);
    self->v.pan_y = resist (self, self->start.pan_y + ty, my, area_h (self));
    break;
  }
  default:
    return;
  }
  apply_view (self);
}

static void
finish_gesture_at_rest (PrielMediaViewer *self)
{
  clear_neighbours (self);
  restore_chrome (self);
}

static void
release_paging (PrielMediaViewer *self,
                double            velocity,
                EbbDevice         device)
{
  double         W = area_w (self), extent = W + PAGE_GAP;
  int            dir = ebb_settle_direction (self->finger, velocity, W, device, &self->preset);
  PrielMediaView to;
  double         vel = px_velocity (self, velocity, extent, device), pv;

  if (dir > 0 && self->position == 0)
    dir = 0;
  if (dir < 0 && self->position + 1 >= n_items (self))
    dir = 0;

  rest_view (self, &to);

  if (dir == 0) {
    pv = progress_velocity (vel, self->v.page, 0, extent);
    note_release_velocity (self, pv, extent);
    start_settle (self, &to, SETTLE_REST, pv);
    return;
  }

  to.page = dir * extent;
  pv = progress_velocity (vel, self->v.page, to.page, extent);
  note_release_velocity (self, pv, extent);
  self->land_pos = dir > 0 ? self->position - 1 : self->position + 1;
  start_settle (self, &to, SETTLE_LAND, pv);
}

static void
begin_close (PrielMediaViewer *self,
             double            vx,
             double            vy)
{
  PrielMediaView to = self->v;

  refresh_tile (self);
  hide_chrome (self);
  to.page = 0;
  to.dx = 0;
  to.dy = 0;
  to.reveal = 0;

  if (self->have_tile && !reduced_motion (self)) {
    graphene_rect_t pic;
    double          dist, vel = 0;

    to.hero = 0;
    to.zoom = 1;
    to.pan_x = to.pan_y = 0;
    slot_rect (self, 1, &pic, NULL, NULL);
    {
      double dxs = self->tile.origin.x + self->tile.size.width / 2 - (pic.origin.x + pic.size.width / 2);
      double dys = self->tile.origin.y + self->tile.size.height / 2 - (pic.origin.y + pic.size.height / 2);

      dist = hypot (dxs, dys);
      if (dist > 1)
        vel = (vx * dxs + vy * dys) / (dist * dist);
    }
    note_release_velocity (self, vel, MAX (dist, 1));
    start_settle (self, &to, SETTLE_CLOSE, vel);
  } else {
    to.hero = self->v.hero;
    to.dx = self->v.dx;
    to.dy = self->v.dy;
    /* A viewer that is still fading in goes back from the opacity it has. */
    if (!self->fading) {
      self->fading = TRUE;
      self->fade_from = MAX (self->v.reveal, VIEW_EPSILON);
    }
    start_settle (self, &to, SETTLE_CLOSE, 0);
  }
}

void
priel_media_viewer_release (PrielMediaViewer *self,
                            double            vx,
                            double            vy,
                            EbbDevice         device)
{
  PrielMediaOwner owner = self->owner;

  self->owner = PRIEL_MEDIA_OWNER_NONE;

  switch (owner) {
  case PRIEL_MEDIA_OWNER_PAGING:
    release_paging (self, is_rtl (self) ? -vx : vx, device);
    break;
  case PRIEL_MEDIA_OWNER_PAN:
    if (self->v.page != 0) {
      release_paging (self, is_rtl (self) ? -vx : vx, device);
    } else {
      PrielMediaView to;

      rest_view (self, &to);
      if (views_equal (&to, &self->v))
        finish_gesture_at_rest (self);
      else
        start_settle (self, &to, SETTLE_REST, 0);
    }
    break;
  case PRIEL_MEDIA_OWNER_DISMISS: {
    double vel = px_velocity (self, vy, self->preset.dismiss_fade_px, device);

    if (self->v.dy > 0 && ebb_decide (self->v.dy, vy, area_h (self), device, &self->dismiss_preset) == EBB_DECISION_COMMIT) {
      fire_haptic (self, EBB_HAPTIC_COMMIT);
      begin_close (self, 0, vel);
    } else {
      PrielMediaView to;
      double         pv;

      rest_view (self, &to);
      pv = progress_velocity (vel, self->v.dy, 0, self->preset.dismiss_fade_px);
      note_release_velocity (self, pv, self->preset.dismiss_fade_px);
      start_settle (self, &to, SETTLE_REST, pv);
    }
    break;
  }
  default:
    break;
  }
}

/* M17 */
void
priel_media_viewer_cancel (PrielMediaViewer *self)
{
  PrielMediaView to;

  if (self->owner == PRIEL_MEDIA_OWNER_NONE && !self->pinch_active)
    return;
  self->owner = PRIEL_MEDIA_OWNER_NONE;
  self->pinch_active = FALSE;
  rest_view (self, &to);
  start_settle (self, &to, SETTLE_REST, 0);
}

/* ---- the pinch ---- */

static double
band_zoom (PrielMediaViewer *self,
           double            asked)
{
  double max = self->preset.zoom_max;
  double d = 1.0 / self->preset.zoom_band;
  double c = self->preset.rubber_band_c;

  if (asked > max)
    return max * (1 + ebb_rubber_band (c * (asked / max - 1), d));
  if (asked < 1)
    return 1 / (1 + ebb_rubber_band (c * (1 / asked - 1), d));
  return asked;
}

void
priel_media_viewer_pinch_begin (PrielMediaViewer *self,
                                double            x,
                                double            y)
{
  double sign = is_rtl (self) ? -1 : 1;

  catch_settle (self);
  ebb_swipe_tracker_set_direction_enabled (self->paging, EBB_SWIPE_POSITIVE, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->paging, EBB_SWIPE_NEGATIVE, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->dismiss, EBB_SWIPE_POSITIVE, FALSE);

  self->owner = PRIEL_MEDIA_OWNER_PINCH;
  self->pinch_active = TRUE;
  self->fading = FALSE;
  self->chrome_before = FALSE;
  set_chrome_state (self, FALSE);

  self->v.page = self->v.dx = self->v.dy = 0;
  self->v.reveal = self->v.hero = 1;
  clear_neighbours (self);

  self->zoom0 = self->v.zoom;
  self->pan0_x = sign * self->v.pan_x;
  self->pan0_y = self->v.pan_y;
  self->f0_x = x;
  self->f0_y = y;
  self->seen_below = self->v.zoom < self->preset.zoom_max;
  self->seen_above = self->v.zoom > 1;
  self->fired_max = self->fired_min = FALSE;
  apply_view (self);
}

void
priel_media_viewer_pinch_scale (PrielMediaViewer *self,
                                double            scale,
                                double            x,
                                double            y)
{
  double W = area_w (self), H = area_h (self), sign = is_rtl (self) ? -1 : 1;
  double asked = self->zoom0 * scale, z, ratio, mx, my, px, py;

  if (!self->pinch_active)
    return;

  /* The limit's haptic, once per limit per pinch, and not for the limit the pinch began on. */
  if (asked >= self->preset.zoom_max) {
    if (self->seen_below && !self->fired_max) {
      self->fired_max = TRUE;
      fire_haptic (self, EBB_HAPTIC_LIMIT);
    }
  } else {
    self->seen_below = TRUE;
  }
  if (asked <= 1) {
    if (self->seen_above && !self->fired_min) {
      self->fired_min = TRUE;
      fire_haptic (self, EBB_HAPTIC_LIMIT);
    }
  } else {
    self->seen_above = TRUE;
  }

  z = band_zoom (self, asked);
  ratio = z / self->zoom0;
  pan_limits (self, z, &mx, &my);
  px = x - W / 2 - (self->f0_x - W / 2 - self->pan0_x) * ratio;
  py = y - H / 2 - (self->f0_y - H / 2 - self->pan0_y) * ratio;

  self->v.zoom = z;
  self->v.pan_x = sign * resist (self, px, mx, W);
  self->v.pan_y = resist (self, py, my, H);
  apply_view (self);
}

void
priel_media_viewer_pinch_end (PrielMediaViewer *self)
{
  PrielMediaView to = self->v;
  double         z = CLAMP (self->v.zoom, 1, self->preset.zoom_max), mx, my;

  if (!self->pinch_active)
    return;
  self->pinch_active = FALSE;
  self->owner = PRIEL_MEDIA_OWNER_NONE;
  self->ignore_drag = TRUE;

  if (fabs (z - 1) < VIEW_EPSILON) {
    z = 1;
    to.pan_x = to.pan_y = 0;
  } else {
    to.pan_x *= z / self->v.zoom;
    to.pan_y *= z / self->v.zoom;
    pan_limits (self, z, &mx, &my);
    to.pan_x = CLAMP (to.pan_x, -mx, mx);
    to.pan_y = CLAMP (to.pan_y, -my, my);
  }
  to.zoom = z;

  self->announce_zoom = TRUE;
  start_settle (self, &to, SETTLE_ZOOM, 0);
}

/* The view that has the zoom Z, about the point (FX, FY) of the viewer. */
static void
zoom_about (PrielMediaViewer *self,
            PrielMediaView   *view,
            double            z,
            double            fx,
            double            fy)
{
  double W = area_w (self), H = area_h (self), sign = is_rtl (self) ? -1 : 1;
  double ratio = z / view->zoom, mx, my, px, py;

  px = sign * view->pan_x;
  px = fx - W / 2 - (fx - W / 2 - px) * ratio;
  py = fy - H / 2 - (fy - H / 2 - view->pan_y) * ratio;
  pan_limits (self, z, &mx, &my);
  view->zoom = z;
  view->pan_x = sign * CLAMP (px, -mx, mx);
  view->pan_y = CLAMP (py, -my, my);
  if (fabs (z - 1) < VIEW_EPSILON)
    view->pan_x = view->pan_y = 0;
}

/* A zoom goes on from a zoom that still runs, and any other settle ends first: the page is turned, the
 * chrome is back. */
static gboolean
can_zoom (PrielMediaViewer *self)
{
  if (!self->open || self->owner != PRIEL_MEDIA_OWNER_NONE)
    return FALSE;
  return (self->anim && self->kind == SETTLE_ZOOM) || skip_settle (self);
}

static void
zoom_to (PrielMediaViewer *self,
         double            z,
         double            fx,
         double            fy)
{
  PrielMediaView to;

  if (!can_zoom (self))
    return;
  catch_settle (self);
  rest_view (self, &to);
  self->v = to;
  zoom_about (self, &to, CLAMP (z, 1, self->preset.zoom_max), fx, fy);
  self->announce_zoom = TRUE;
  start_settle (self, &to, SETTLE_ZOOM, 0);
}

/* A step counts from the zoom the last one goes to, so that four quick presses are four steps. */
static void
zoom_by (PrielMediaViewer *self,
         double            factor,
         double            fx,
         double            fy)
{
  if (can_zoom (self))
    zoom_to (self, (self->anim ? self->to.zoom : self->v.zoom) * factor, fx, fy);
}

/* ---- paging by an action ---- */

static void
step_to (PrielMediaViewer *self,
         int               direction)
{
  PrielMediaView to;

  if (!self->open || self->owner != PRIEL_MEDIA_OWNER_NONE)
    return;
  if (!skip_settle (self))
    return;
  if ((direction < 0 && self->position == 0) || (direction > 0 && self->position + 1 >= n_items (self)))
    return;

  ensure_neighbours (self);
  rest_view (self, &to);
  self->v = to;
  to.page = -direction * (area_w (self) + PAGE_GAP);
  self->land_pos = direction > 0 ? self->position + 1 : self->position - 1;
  hide_chrome (self);
  start_settle (self, &to, SETTLE_LAND, 0);
}

static void
jump_to (PrielMediaViewer *self,
         guint             position)
{
  if (!self->open || position == self->position || position >= n_items (self))
    return;
  stop_animation (self);
  self->owner = PRIEL_MEDIA_OWNER_NONE;
  show_position (self, position);
  restore_chrome (self);
  announce_position (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_POSITION]);
}

/* ---- the trackers and gestures ---- */

static void
set_quiet (PrielMediaViewer *self,
           GdkDevice        *device)
{
  self->quiet = device && gdk_device_get_source (device) != GDK_SOURCE_TOUCHSCREEN;
}

gboolean
priel_media_viewer_get_claimable (PrielMediaViewer *self,
                                  PrielMediaOwner   owner,
                                  int               direction)
{
  if (!self->open || !gtk_widget_get_mapped (GTK_WIDGET (self)))
    return FALSE;

  switch (owner) {
  case PRIEL_MEDIA_OWNER_PAGING:
    return !is_zoomed (self) && (direction != 0);
  case PRIEL_MEDIA_OWNER_DISMISS:
    return !is_zoomed (self) && direction > 0;
  case PRIEL_MEDIA_OWNER_PAN:
    return is_zoomed (self);
  case PRIEL_MEDIA_OWNER_PINCH:
    return TRUE;
  default:
    return FALSE;
  }
}

void
priel_media_viewer_prepare_touch (PrielMediaViewer *self)
{
  /* A new touch or scroll is a new gesture: M18's ignore of the rest of the old one ends. */
  if (!self->pinch_active)
    self->ignore_drag = FALSE;
  gboolean after = priel_media_viewer_get_claimable (self, PRIEL_MEDIA_OWNER_PAGING, 1);
  gboolean before = priel_media_viewer_get_claimable (self, PRIEL_MEDIA_OWNER_PAGING, -1);

  ebb_swipe_tracker_set_direction_enabled (self->paging, EBB_SWIPE_POSITIVE, before && !self->ignore_drag);
  ebb_swipe_tracker_set_direction_enabled (self->paging, EBB_SWIPE_NEGATIVE, after && !self->ignore_drag);
  ebb_swipe_tracker_set_direction_enabled (self->dismiss, EBB_SWIPE_POSITIVE,
                                           priel_media_viewer_get_claimable (self, PRIEL_MEDIA_OWNER_DISMISS, 1) && !self->ignore_drag);
}

static void
probe_drag_begin_cb (GtkGestureDrag   *gesture,
                     double x          G_GNUC_UNUSED,
                     double y          G_GNUC_UNUSED,
                     PrielMediaViewer *self)
{
  set_quiet (self, gtk_gesture_get_device (GTK_GESTURE (gesture)));
  priel_media_viewer_prepare_touch (self);
}

static void
probe_scroll_begin_cb (GtkEventControllerScroll *scroll,
                       PrielMediaViewer         *self)
{
  set_quiet (self, gtk_event_controller_get_current_event_device (GTK_EVENT_CONTROLLER (scroll)));
  priel_media_viewer_prepare_touch (self);
}

static gboolean
legacy_cb (GtkEventControllerLegacy *controller G_GNUC_UNUSED,
           GdkEvent                            *event,
           PrielMediaViewer                    *self)
{
  switch (gdk_event_get_event_type (event)) {
  case GDK_TOUCH_BEGIN:
  case GDK_TOUCH_UPDATE:
  case GDK_BUTTON_PRESS:
  case GDK_MOTION_NOTIFY: {
    GtkNative       *native = gtk_widget_get_native (GTK_WIDGET (self));
    graphene_point_t out;
    double           x, y, sx, sy;

    if (!native)
      break;
    gdk_event_get_position (event, &x, &y);
    gtk_native_get_surface_transform (native, &sx, &sy);
    if (gtk_widget_compute_point (GTK_WIDGET (native), GTK_WIDGET (self), &GRAPHENE_POINT_INIT (x - sx, y - sy), &out))
      self->legacy_x = out.x;
    break;
  }
  default:
    break;
  }
  return GDK_EVENT_PROPAGATE;
}

/* ---- paging tracker ---- */

static void
paging_begin_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                 int                      device,
                 PrielMediaViewer        *self)
{
  if (self->owner != PRIEL_MEDIA_OWNER_NONE || self->pinch_active)
    return;
  priel_media_viewer_claim (self, PRIEL_MEDIA_OWNER_PAGING, device);
  self->origin = 0;
  self->origin_pending = device != EBB_DEVICE_TOUCHPAD;
}

static void
paging_update_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                  double                   offset,
                  int device               G_GNUC_UNUSED,
                  PrielMediaViewer        *self)
{
  if (self->owner != PRIEL_MEDIA_OWNER_PAGING)
    return;
  if (self->origin_pending) {
    self->origin = offset;
    self->origin_pending = FALSE;
  }
  priel_media_viewer_move (self, is_rtl (self) ? -(offset - self->origin) : offset - self->origin, 0);
}

static void
paging_end_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
               double offset            G_GNUC_UNUSED,
               double                   velocity,
               int                      device,
               PrielMediaViewer        *self)
{
  if (self->owner != PRIEL_MEDIA_OWNER_PAGING)
    return;
  priel_media_viewer_release (self, is_rtl (self) ? -velocity : velocity, 0, device);
}

static void
paging_cancel_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                  int device               G_GNUC_UNUSED,
                  PrielMediaViewer        *self)
{
  if (self->owner == PRIEL_MEDIA_OWNER_PAGING)
    priel_media_viewer_cancel (self);
}

/* ---- dismiss tracker ---- */

static void
dismiss_begin_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                  int                      device,
                  PrielMediaViewer        *self)
{
  if (self->owner != PRIEL_MEDIA_OWNER_NONE || self->pinch_active)
    return;
  priel_media_viewer_claim (self, PRIEL_MEDIA_OWNER_DISMISS, device);
  self->origin = 0;
  self->origin_pending = device != EBB_DEVICE_TOUCHPAD;
}

static void
dismiss_update_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                   double                   offset,
                   int                      device,
                   PrielMediaViewer        *self)
{
  double tx = 0;

  if (self->owner != PRIEL_MEDIA_OWNER_DISMISS)
    return;
  if (self->origin_pending) {
    self->origin = offset;
    self->legacy_origin_x = self->legacy_x;
    self->origin_pending = FALSE;
  }
  if (device != EBB_DEVICE_TOUCHPAD)
    tx = self->legacy_x - self->legacy_origin_x;
  priel_media_viewer_move (self, tx, offset - self->origin);
}

static void
dismiss_end_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                double offset            G_GNUC_UNUSED,
                double                   velocity,
                int                      device,
                PrielMediaViewer        *self)
{
  if (self->owner != PRIEL_MEDIA_OWNER_DISMISS)
    return;
  priel_media_viewer_release (self, 0, velocity, device);
}

static void
dismiss_cancel_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                   int device               G_GNUC_UNUSED,
                   PrielMediaViewer        *self)
{
  if (self->owner == PRIEL_MEDIA_OWNER_DISMISS)
    priel_media_viewer_cancel (self);
}

/* ---- the pan ---- */

static void
pan_begin_cb (GtkGestureDrag   *gesture,
              double x          G_GNUC_UNUSED,
              double y          G_GNUC_UNUSED,
              PrielMediaViewer *self)
{
  GdkDevice *device = gtk_gesture_get_device (GTK_GESTURE (gesture));
  gboolean   mouse = device && gdk_device_get_source (device) == GDK_SOURCE_MOUSE;

  self->pan_pending = self->open && !self->pinch_active && !self->ignore_drag &&
                      (!mouse || self->allow_mouse_drag);
  ebb_velocity_reset (&self->vel_x);
  ebb_velocity_reset (&self->vel_y);
}

static void
pan_update_cb (GtkGestureDrag   *gesture,
               double            ox,
               double            oy,
               PrielMediaViewer *self)
{
  guint32 time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));

  if (self->pinch_active) {
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
    return;
  }

  if (self->owner == PRIEL_MEDIA_OWNER_PAN) {
    ebb_velocity_add (&self->vel_x, time, ox - self->pan_ox - self->vel_x.position);
    ebb_velocity_add (&self->vel_y, time, oy - self->pan_oy - self->vel_y.position);
    priel_media_viewer_move (self, ox - self->pan_ox, oy - self->pan_oy);
    return;
  }

  if (!self->pan_pending || self->owner != PRIEL_MEDIA_OWNER_NONE)
    return;
  if (!is_zoomed (self)) {
    self->pan_pending = FALSE;
    return;
  }
  if (hypot (ox, oy) < self->preset.drag_threshold - 1e-9)
    return;

  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  set_quiet (self, gtk_gesture_get_device (GTK_GESTURE (gesture)));
  priel_media_viewer_claim (self, PRIEL_MEDIA_OWNER_PAN, EBB_DEVICE_TOUCHSCREEN);
  self->pan_ox = ox;
  self->pan_oy = oy;
  ebb_velocity_reset (&self->vel_x);
  ebb_velocity_reset (&self->vel_y);
}

static void
pan_end_cb (GtkGestureDrag   *gesture,
            double offset_x   G_GNUC_UNUSED,
            double offset_y   G_GNUC_UNUSED,
            PrielMediaViewer *self)
{
  guint32 time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));

  self->pan_pending = FALSE;
  if (self->owner != PRIEL_MEDIA_OWNER_PAN)
    return;
  priel_media_viewer_release (self, ebb_velocity_get (&self->vel_x, time), ebb_velocity_get (&self->vel_y, time),
                              EBB_DEVICE_TOUCHSCREEN);
}

static void
pan_cancel_cb (GtkGesture *gesture        G_GNUC_UNUSED,
               GdkEventSequence *sequence G_GNUC_UNUSED,
               PrielMediaViewer          *self)
{
  self->pan_pending = FALSE;
  if (self->owner == PRIEL_MEDIA_OWNER_PAN)
    priel_media_viewer_cancel (self);
}

/* ---- the pinch ---- */

static void
zoom_begin_cb (GtkGesture                *gesture,
               GdkEventSequence *sequence G_GNUC_UNUSED,
               PrielMediaViewer          *self)
{
  double x = area_w (self) / 2, y = area_h (self) / 2;

  /* The claim is never revised: a second finger during a page turn or a dismiss changes nothing. */
  if (!self->open || (self->owner != PRIEL_MEDIA_OWNER_NONE && self->owner != PRIEL_MEDIA_OWNER_PINCH)) {
    gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_DENIED);
    return;
  }

  gtk_gesture_get_bounding_box_center (gesture, &x, &y);
  gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_CLAIMED);
  priel_media_viewer_pinch_begin (self, x, y);
}

static void
zoom_scale_cb (GtkGestureZoom   *gesture,
               double            scale,
               PrielMediaViewer *self)
{
  double x = area_w (self) / 2, y = area_h (self) / 2;

  gtk_gesture_get_bounding_box_center (GTK_GESTURE (gesture), &x, &y);
  priel_media_viewer_pinch_scale (self, scale, x, y);
}

static void
zoom_end_cb (GtkGesture *gesture        G_GNUC_UNUSED,
             GdkEventSequence *sequence G_GNUC_UNUSED,
             PrielMediaViewer          *self)
{
  priel_media_viewer_pinch_end (self);
}

/* ---- the taps ---- */

static void
set_chrome_toggle (PrielMediaViewer *self,
                   gboolean          visible)
{
  self->chrome_before = visible;
  set_chrome_state (self, visible);
}

static gboolean
tap_cb (gpointer data)
{
  PrielMediaViewer *self = data;

  self->tap_id = 0;
  if (self->open && self->owner == PRIEL_MEDIA_OWNER_NONE)
    set_chrome_toggle (self, !self->chrome_visible);
  return G_SOURCE_REMOVE;
}

static void
click_released_cb (GtkGestureClick  *gesture,
                   int               n_press,
                   double            x,
                   double            y,
                   PrielMediaViewer *self)
{
  GtkSettings *settings = gtk_widget_get_settings (GTK_WIDGET (self));
  int          time = 0;
  gboolean     handled = FALSE;

  if (!self->open || self->pinch_active)
    return;

  if (n_press == 1) {
    g_object_get (settings, "gtk-double-click-time", &time, NULL);
    g_clear_handle_id (&self->tap_id, g_source_remove);
    self->tap_id = g_timeout_add (time, tap_cb, self);
    return;
  }

  if (n_press != 2)
    return;
  g_clear_handle_id (&self->tap_id, g_source_remove);
  g_signal_emit (self, signals[SIGNAL_DOUBLE_TAPPED], 0, x, y, &handled);
  if (handled)
    return;

  self->chrome_before = FALSE;
  set_chrome_state (self, FALSE);
  zoom_to (self, is_zoomed (self) ? 1 : self->preset.zoom_double_tap, x, y);
  (void) gesture;
}

/* ---- the wheel ---- */

static gboolean
wheel_cb (GtkEventControllerScroll *controller,
          double dx                 G_GNUC_UNUSED,
          double                    dy,
          PrielMediaViewer         *self)
{
  GdkModifierType state = gtk_event_controller_get_current_event_state (GTK_EVENT_CONTROLLER (controller));
  double          x = area_w (self) / 2, y = area_h (self) / 2;
  double          step = self->preset.zoom_key_step;

  if (!(state & GDK_CONTROL_MASK) || !self->open)
    return GDK_EVENT_PROPAGATE;

  if (self->have_pointer) {
    x = self->pointer_x;
    y = self->pointer_y;
  }
  zoom_by (self, dy < 0 ? step : 1 / step, x, y);
  return GDK_EVENT_STOP;
}

static void
motion_cb (GtkEventControllerMotion *controller G_GNUC_UNUSED,
           double                               x,
           double                               y,
           PrielMediaViewer                    *self)
{
  self->pointer_x = x;
  self->pointer_y = y;
  self->have_pointer = TRUE;
}

static void
leave_cb (GtkEventControllerMotion *controller G_GNUC_UNUSED,
          PrielMediaViewer                    *self)
{
  self->have_pointer = FALSE;
}

/* ---- the keys ---- */

/* The arrows: an item before or after at fit size, a pan of a tenth of the area while zoomed. */
static gboolean
arrow_cb (GtkWidget         *widget,
          GVariant          *args,
          gpointer user_data G_GNUC_UNUSED)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);
  int               dx = 0, dy = 0;
  PrielMediaView    to;
  double            mx, my, sign = is_rtl (self) ? -1 : 1;

  g_variant_get (args, "(ii)", &dx, &dy);
  if (!self->open || self->owner != PRIEL_MEDIA_OWNER_NONE)
    return GDK_EVENT_PROPAGATE;
  /* A pan in the middle of a zoom would leave the zoom there. */
  if (!skip_settle (self))
    return GDK_EVENT_STOP;

  if (!is_zoomed (self)) {
    if (dx == 0)
      return GDK_EVENT_PROPAGATE;
    step_to (self, dx * (int) sign);
    return GDK_EVENT_STOP;
  }

  to = self->v;
  pan_limits (self, to.zoom, &mx, &my);
  /* The arrow moves the window over the picture, so the picture goes the other way. */
  to.pan_x = CLAMP (to.pan_x - sign * dx * area_w (self) / 10, -mx, mx);
  to.pan_y = CLAMP (to.pan_y - dy * area_h (self) / 10, -my, my);
  self->v = to;
  apply_view (self);
  return GDK_EVENT_STOP;
}

static void
action_cb (GtkWidget          *widget,
           const char         *action_name,
           GVariant *parameter G_GNUC_UNUSED)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);
  double            W = area_w (self), H = area_h (self);
  double            step = self->preset.zoom_key_step;

  if (g_str_equal (action_name, "viewer.close"))
    priel_media_viewer_close (self);
  else if (g_str_equal (action_name, "viewer.previous"))
    step_to (self, -1);
  else if (g_str_equal (action_name, "viewer.next"))
    step_to (self, 1);
  else if (g_str_equal (action_name, "viewer.first"))
    jump_to (self, 0);
  else if (g_str_equal (action_name, "viewer.last"))
    jump_to (self, n_items (self) ? n_items (self) - 1 : 0);
  else if (g_str_equal (action_name, "viewer.zoom-in"))
    zoom_by (self, step, W / 2, H / 2);
  else if (g_str_equal (action_name, "viewer.zoom-out"))
    zoom_by (self, 1 / step, W / 2, H / 2);
  else if (g_str_equal (action_name, "viewer.zoom-reset"))
    zoom_to (self, 1, W / 2, H / 2);
}

/* ---- the opening ---- */

/* Nothing shows yet: the item waits at the start of its grow or its fade. */
static void
show_opening (PrielMediaViewer *self)
{
  self->v = (PrielMediaView){ 0, 0, 0, 0, 0, 1, 0, 0 };
  self->fading = !self->have_tile || reduced_motion (self);
  if (self->fading) {
    self->v.hero = 1;
    self->fade_from = 1;
  }
  apply_view (self);
}

static gboolean
open_tick_cb (GtkWidget           *widget,
              GdkFrameClock *clock G_GNUC_UNUSED,
              gpointer data        G_GNUC_UNUSED)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);
  PrielMediaView    to = { 0, 0, 0, 1, 1, 1, 0, 0 };

  self->open_tick_id = 0;
  refresh_tile (self);
  show_opening (self);
  start_settle (self, &to, SETTLE_OPEN, 0);
  return G_SOURCE_REMOVE;
}

/* In the next frame, because this one is being laid out. */
static void
start_pending_open (PrielMediaViewer *self)
{
  if (self->open_pending && !self->open_tick_id && gtk_widget_get_mapped (GTK_WIDGET (self)) && area_w (self) > 0)
    self->open_tick_id = gtk_widget_add_tick_callback (GTK_WIDGET (self), open_tick_cb, NULL, NULL);
}

/* ---- widget ---- */

static void
measure (GtkWidget *widget          G_GNUC_UNUSED,
         GtkOrientation orientation G_GNUC_UNUSED,
         int for_size               G_GNUC_UNUSED,
         int                       *minimum,
         int                       *natural,
         int                       *minimum_baseline,
         int                       *natural_baseline)
{
  *minimum = *natural = 0;
  *minimum_baseline = *natural_baseline = -1;
}

static void
size_allocate (GtkWidget   *widget,
               int          width,
               int          height,
               int baseline G_GNUC_UNUSED)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);

  ebb_swipe_tracker_set_extent (self->paging, width + PAGE_GAP);
  ebb_swipe_tracker_set_extent (self->dismiss, self->preset.touchpad_base_distance);

  gtk_widget_allocate (self->dimming, width, height, -1, NULL);
  gtk_widget_allocate (self->backdrop, width, height, -1, NULL);

  for (int slot = 0; slot < 3; slot++) {
    graphene_rect_t rect;

    if (!self->items[slot] || !gtk_widget_should_layout (self->items[slot]))
      continue;
    slot_rect (self, slot, &rect, NULL, NULL);
    gtk_widget_size_allocate (self->items[slot],
                              &(GtkAllocation){ (int) rect.origin.x, (int) rect.origin.y, (int) rect.size.width, (int) rect.size.height }, -1);
  }

  gtk_widget_allocate (self->chrome, width, height, -1, NULL);
  start_pending_open (self);
}

static void
snapshot (GtkWidget   *widget,
          GtkSnapshot *snapshot)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);

  if (!self->open)
    return;

  gtk_widget_snapshot_child (widget, self->dimming, snapshot);
  /* Pushed here and not through gtk_widget_set_opacity (), which keeps eight bits: the reveal is a
   * driven value and has to reach the screen as it is. */
  gtk_snapshot_push_opacity (snapshot, self->backdrop_alpha);
  gtk_widget_snapshot_child (widget, self->backdrop, snapshot);
  gtk_snapshot_pop (snapshot);

  for (int slot = 0; slot < 3; slot++) {
    graphene_rect_t rect, clip;
    gboolean        has_clip = FALSE;

    if (!self->items[slot])
      continue;
    if (slot == 1) {
      slot_rect (self, slot, &rect, &clip, &has_clip);
    }
    if (has_clip) {
      gtk_snapshot_push_clip (snapshot, &clip);
      gtk_widget_snapshot_child (widget, self->items[slot], snapshot);
      gtk_snapshot_pop (snapshot);
    } else {
      gtk_widget_snapshot_child (widget, self->items[slot], snapshot);
    }
  }

  gtk_widget_snapshot_child (widget, self->chrome, snapshot);
}

static void
realize (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_media_viewer_parent_class)->realize (widget);
  priel_stylesheet_add (gtk_widget_get_display (widget), "media-viewer");
}

static void
map (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_media_viewer_parent_class)->map (widget);
  update_actions (PRIEL_MEDIA_VIEWER (widget));
  start_pending_open (PRIEL_MEDIA_VIEWER (widget));
}

static void
unmap (GtkWidget *widget)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);

  /* M19: a finger still down has decided nothing, and every settle skips to its end. */
  if (self->owner != PRIEL_MEDIA_OWNER_NONE || self->pinch_active) {
    PrielMediaView to;

    self->owner = PRIEL_MEDIA_OWNER_NONE;
    self->pinch_active = FALSE;
    stop_animation (self);
    rest_view (self, &to);
    self->to = to;
    self->kind = SETTLE_REST;
    finish_settle (self);
  } else {
    skip_settle (self);
  }

  GTK_WIDGET_CLASS (priel_media_viewer_parent_class)->unmap (widget);
}

static void
direction_changed (GtkWidget                *widget,
                   GtkTextDirection previous G_GNUC_UNUSED)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);

  ebb_swipe_tracker_set_reversed (self->paging, is_rtl (self));
  if (self->owner != PRIEL_MEDIA_OWNER_NONE)
    priel_media_viewer_cancel (self);
  gtk_widget_queue_allocate (widget);
}

static gboolean
focus (GtkWidget       *widget,
       GtkDirectionType direction)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (widget);

  if (!self->open)
    return GTK_WIDGET_CLASS (priel_media_viewer_parent_class)->focus (widget, direction);

  /* The focus is trapped: with the chrome hidden there is nothing to reach, and past its last
   * button it comes back to the viewer. */
  if (!self->chrome_visible) {
    gtk_widget_grab_focus (widget);
    return TRUE;
  }
  if (!GTK_WIDGET_CLASS (priel_media_viewer_parent_class)->focus (widget, direction))
    gtk_widget_grab_focus (widget);
  return TRUE;
}

static void
items_changed_cb (GListModel *model G_GNUC_UNUSED,
                  guint             position,
                  guint             removed,
                  guint             added,
                  PrielMediaViewer *self)
{
  guint    was = self->position;
  gboolean before = position + removed <= was; /* the item that shows is still there, maybe elsewhere */
  gboolean beside = before ? position + removed == was : position == was + 1;
  gboolean moving = self->owner != PRIEL_MEDIA_OWNER_NONE || self->motion_info.running;

  if (!self->open)
    return;

  if (n_items (self) == 0) {
    close_now (self);
    return;
  }

  if (before) {
    self->position += added - removed;
    self->land_pos += added - removed;
  }
  /* M18: the item that shows is another one now, or one that moves next to it. A change anywhere else
   * leaves the view, and a zoom, alone. */
  if ((!before && position <= was) || (beside && moving)) {
    drop (self);
  } else {
    update_counter (self);
    update_actions (self);
  }
  if (self->position != was)
    g_object_notify_by_pspec (G_OBJECT (self), props[PROP_POSITION]);
}

/* ---- construction ---- */

static void
set_model_internal (PrielMediaViewer *self,
                    GListModel       *model)
{
  if (self->model == model)
    return;

  if (self->model)
    g_signal_handlers_disconnect_by_func (self->model, items_changed_cb, self);
  g_set_object (&self->model, model);
  if (model)
    g_signal_connect (model, "items-changed", G_CALLBACK (items_changed_cb), self);
  update_actions (self);
}

static void
dispose (GObject *object)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (object);

  stop_animation (self);
  g_clear_handle_id (&self->tap_id, g_source_remove);
  if (self->model)
    g_signal_handlers_disconnect_by_func (self->model, items_changed_cb, self);
  g_clear_object (&self->model);
  clear_items (self);

  if (self->chrome) {
    GtkWidget *child;

    while ((child = gtk_widget_get_first_child (self->chrome)))
      gtk_widget_unparent (child);
    g_clear_pointer (&self->chrome, gtk_widget_unparent);
  }
  g_clear_pointer (&self->backdrop, gtk_widget_unparent);
  g_clear_pointer (&self->dimming, gtk_widget_unparent);
  self->back = self->zoom_in = self->zoom_out = self->counter = self->caption_label = self->app_chrome = NULL;

  g_clear_weak_pointer (&self->prev_focus);
  g_clear_object (&self->paging);
  g_clear_object (&self->dismiss);
  g_clear_pointer (&self->haptics, ebb_haptics_free);

  if (self->create_free)
    self->create_free (self->create_data);
  self->create_free = NULL;
  if (self->tile_free)
    self->tile_free (self->tile_data);
  self->tile_free = NULL;

  G_OBJECT_CLASS (priel_media_viewer_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (object);

  g_free (self->caption);
  g_free (self->description);

  G_OBJECT_CLASS (priel_media_viewer_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (object);

  switch (prop_id) {
  case PROP_MODEL:
    g_value_set_object (value, self->model);
    break;
  case PROP_POSITION:
    g_value_set_uint (value, self->position);
    break;
  case PROP_CHROME:
    g_value_set_object (value, self->app_chrome);
    break;
  case PROP_CAPTION:
    g_value_set_string (value, self->caption);
    break;
  case PROP_ZOOM:
    g_value_set_double (value, self->v.zoom);
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    g_value_set_boolean (value, self->allow_mouse_drag);
    break;
  case PROP_OPEN:
    g_value_set_boolean (value, self->open);
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
set_property (GObject      *object,
              guint         prop_id,
              const GValue *value,
              GParamSpec   *pspec)
{
  PrielMediaViewer *self = PRIEL_MEDIA_VIEWER (object);

  switch (prop_id) {
  case PROP_POSITION:
    priel_media_viewer_set_position (self, g_value_get_uint (value));
    break;
  case PROP_CHROME:
    priel_media_viewer_set_chrome (self, g_value_get_object (value));
    break;
  case PROP_CAPTION:
    priel_media_viewer_set_caption (self, g_value_get_string (value));
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    priel_media_viewer_set_allow_mouse_drag (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_media_viewer_class_init (PrielMediaViewerClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);
  static const struct
  {
    guint       key;
    const char *action;
  } key_actions[] = {
    { GDK_KEY_Page_Up, "viewer.previous" },
    { GDK_KEY_Page_Down, "viewer.next" },
    { GDK_KEY_Home, "viewer.first" },
    { GDK_KEY_End, "viewer.last" },
    { GDK_KEY_plus, "viewer.zoom-in" },
    { GDK_KEY_equal, "viewer.zoom-in" },
    { GDK_KEY_KP_Add, "viewer.zoom-in" },
    { GDK_KEY_minus, "viewer.zoom-out" },
    { GDK_KEY_KP_Subtract, "viewer.zoom-out" },
    { GDK_KEY_0, "viewer.zoom-reset" },
    { GDK_KEY_KP_0, "viewer.zoom-reset" },
    { GDK_KEY_Escape, "viewer.close" },
    { GDK_KEY_BackSpace, "viewer.close" },
  };
  static const struct
  {
    guint key;
    int   dx, dy;
  } arrows[] = {
    { GDK_KEY_Left, -1, 0 },
    { GDK_KEY_KP_Left, -1, 0 },
    { GDK_KEY_Right, 1, 0 },
    { GDK_KEY_KP_Right, 1, 0 },
    { GDK_KEY_Up, 0, -1 },
    { GDK_KEY_KP_Up, 0, -1 },
    { GDK_KEY_Down, 0, 1 },
    { GDK_KEY_KP_Down, 0, 1 },
  };

  object_class->dispose = dispose;
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  widget_class->measure = measure;
  widget_class->size_allocate = size_allocate;
  widget_class->snapshot = snapshot;
  widget_class->realize = realize;
  widget_class->map = map;
  widget_class->unmap = unmap;
  widget_class->focus = focus;
  widget_class->direction_changed = direction_changed;

  /**
   * PrielMediaViewer:model:
   *
   * The items, set by [method@Priel.MediaViewer.bind_model].
   */
  props[PROP_MODEL] = g_param_spec_object ("model", NULL, NULL, G_TYPE_LIST_MODEL,
                                           G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMediaViewer:position:
   *
   * The item that shows.
   */
  props[PROP_POSITION] = g_param_spec_uint ("position", NULL, NULL, 0, G_MAXUINT, 0,
                                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMediaViewer:chrome:
   *
   * The app's widget across the bottom of the chrome.
   */
  props[PROP_CHROME] = g_param_spec_object ("chrome", NULL, NULL, GTK_TYPE_WIDGET,
                                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMediaViewer:caption:
   *
   * The text of the caption pill, or `NULL` for none.
   */
  props[PROP_CAPTION] = g_param_spec_string ("caption", NULL, NULL, NULL,
                                             G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMediaViewer:zoom:
   *
   * The zoom now, 1 being the item fitted to the viewer.
   */
  props[PROP_ZOOM] = g_param_spec_double ("zoom", NULL, NULL, 0, G_MAXDOUBLE, 1,
                                          G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMediaViewer:allow-mouse-drag:
   *
   * Whether a drag with the primary mouse button pages and dismisses.
   */
  props[PROP_ALLOW_MOUSE_DRAG] = g_param_spec_boolean ("allow-mouse-drag", NULL, NULL, FALSE,
                                                       G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMediaViewer:open: (getter get_open)
   *
   * Whether the viewer is open.
   */
  props[PROP_OPEN] = g_param_spec_boolean ("open", NULL, NULL, FALSE,
                                           G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  /**
   * PrielMediaViewer::closed:
   * @self: the viewer
   *
   * Emitted when the viewer has finished closing.
   */
  signals[SIGNAL_CLOSED] = g_signal_new ("closed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);

  /**
   * PrielMediaViewer::double-tapped:
   * @self: the viewer
   * @x: the x coordinate of the tap
   * @y: the y coordinate of the tap
   *
   * Emitted on a double tap.
   *
   * Returns: `TRUE` if the app handled it, so that the zoom does not toggle
   */
  signals[SIGNAL_DOUBLE_TAPPED] = g_signal_new ("double-tapped", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                                g_signal_accumulator_true_handled, NULL, NULL,
                                                G_TYPE_BOOLEAN, 2, G_TYPE_DOUBLE, G_TYPE_DOUBLE);

  gtk_widget_class_install_action (widget_class, "viewer.close", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "viewer.previous", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "viewer.next", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "viewer.first", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "viewer.last", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "viewer.zoom-in", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "viewer.zoom-out", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "viewer.zoom-reset", NULL, action_cb);

  for (guint i = 0; i < G_N_ELEMENTS (key_actions); i++)
    gtk_widget_class_add_binding_action (widget_class, key_actions[i].key, 0, key_actions[i].action, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (arrows); i++)
    gtk_widget_class_add_binding (widget_class, arrows[i].key, 0, arrow_cb, "(ii)", arrows[i].dx, arrows[i].dy);

  gtk_widget_class_set_css_name (widget_class, "media-viewer");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GROUP);
}

static GtkWidget *
private_node (const char *css_class)
{
  GtkWidget *widget = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  gtk_widget_add_css_class (widget, css_class);
  gtk_widget_set_can_target (widget, FALSE);
  return widget;
}

static GtkWidget *
osd_button (const char *icon,
            const char *action,
            const char *label)
{
  GtkWidget *button = gtk_button_new_from_icon_name (icon);

  gtk_widget_add_css_class (button, "osd");
  gtk_widget_add_css_class (button, "circular");
  gtk_actionable_set_action_name (GTK_ACTIONABLE (button), action);
  gtk_widget_set_tooltip_text (button, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  return button;
}

static void
priel_media_viewer_init (PrielMediaViewer *self)
{
  GtkLayoutManager *layout;

  self->v = (PrielMediaView){ 0, 0, 0, 0, 0, 1, 0, 0 };
  self->notified_zoom = 1;
  priel_adwaita_preset (FALSE, &self->preset);
  priel_adwaita_preset (TRUE, &self->dismiss_preset);
  self->dismiss_preset.arm_px = self->dismiss_preset.dismiss_arm_px;
  self->dismiss_preset.arm_fraction = 0;
  ebb_velocity_init (&self->vel_x, self->preset.estimator, self->preset.velocity_window_ms, self->preset.velocity_idle_gap_ms);
  ebb_velocity_init (&self->vel_y, self->preset.estimator, self->preset.velocity_window_ms, self->preset.velocity_idle_gap_ms);
  self->vel_x.from_release = self->vel_y.from_release = self->preset.velocity_from_release;

  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);
  gtk_widget_set_can_target (GTK_WIDGET (self), FALSE);
  gtk_widget_set_focusable (GTK_WIDGET (self), TRUE);
  gtk_widget_set_can_focus (GTK_WIDGET (self), FALSE);
  gtk_accessible_update_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Media viewer"), -1);

  self->dimming = private_node ("dimming");
  gtk_widget_set_parent (self->dimming, GTK_WIDGET (self));
  self->backdrop = private_node ("backdrop");
  gtk_widget_set_parent (self->backdrop, GTK_WIDGET (self));

  layout = gtk_custom_layout_new (NULL, chrome_measure, chrome_allocate);
  self->chrome = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_layout_manager (self->chrome, layout);
  gtk_widget_add_css_class (self->chrome, "chrome");
  gtk_widget_set_can_target (self->chrome, FALSE);
  gtk_widget_set_parent (self->chrome, GTK_WIDGET (self));

  self->back = osd_button ("go-previous-symbolic", "viewer.close", _ ("Close"));
  self->zoom_out = osd_button ("zoom-out-symbolic", "viewer.zoom-out", _ ("Zoom Out"));
  self->zoom_in = osd_button ("zoom-in-symbolic", "viewer.zoom-in", _ ("Zoom In"));
  self->counter = g_object_new (GTK_TYPE_LABEL, "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION, NULL);
  gtk_widget_add_css_class (self->counter, "osd");
  gtk_widget_add_css_class (self->counter, "counter");
  self->caption_label = gtk_label_new (NULL);
  gtk_widget_add_css_class (self->caption_label, "osd");
  gtk_widget_add_css_class (self->caption_label, "caption");
  gtk_label_set_wrap (GTK_LABEL (self->caption_label), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (self->caption_label), PANGO_WRAP_WORD_CHAR);
  gtk_label_set_lines (GTK_LABEL (self->caption_label), 2);
  gtk_label_set_ellipsize (GTK_LABEL (self->caption_label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_visible (self->caption_label, FALSE);

  gtk_widget_set_parent (self->back, self->chrome);
  gtk_widget_set_parent (self->counter, self->chrome);
  gtk_widget_set_parent (self->caption_label, self->chrome);
  gtk_widget_set_parent (self->zoom_out, self->chrome);
  gtk_widget_set_parent (self->zoom_in, self->chrome);

  /* The two probes answer before the trackers' own gestures can claim. */
  self->probe_drag = gtk_gesture_drag_new ();
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->probe_drag), GTK_PHASE_CAPTURE);
  g_signal_connect (self->probe_drag, "drag-begin", G_CALLBACK (probe_drag_begin_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->probe_drag));

  self->probe_scroll = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  gtk_event_controller_set_propagation_phase (self->probe_scroll, GTK_PHASE_CAPTURE);
  g_signal_connect (self->probe_scroll, "scroll-begin", G_CALLBACK (probe_scroll_begin_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->probe_scroll);

  /* The sideways travel of a dismiss comes from the raw events: a claimed sequence denies every
   * gesture but its own, and the dismiss tracker only knows its axis. */
  self->legacy = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (self->legacy, GTK_PHASE_CAPTURE);
  g_signal_connect (self->legacy, "event", G_CALLBACK (legacy_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->legacy);

  self->paging = ebb_swipe_tracker_new (GTK_WIDGET (self), GTK_ORIENTATION_HORIZONTAL, &self->preset);
  ebb_swipe_tracker_set_mouse_enabled (self->paging, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->paging, EBB_SWIPE_POSITIVE, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->paging, EBB_SWIPE_NEGATIVE, FALSE);
  ebb_swipe_tracker_set_reversed (self->paging, is_rtl (self));
  g_signal_connect (self->paging, "begin", G_CALLBACK (paging_begin_cb), self);
  g_signal_connect (self->paging, "update", G_CALLBACK (paging_update_cb), self);
  g_signal_connect (self->paging, "end", G_CALLBACK (paging_end_cb), self);
  g_signal_connect (self->paging, "cancel", G_CALLBACK (paging_cancel_cb), self);

  /* The vertical tracker is made second: GTK offers an event to the controller added last first,
   * and on an exact tie the vertical one wins. */
  self->dismiss = ebb_swipe_tracker_new (GTK_WIDGET (self), GTK_ORIENTATION_VERTICAL, &self->dismiss_preset);
  ebb_swipe_tracker_set_mouse_enabled (self->dismiss, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->dismiss, EBB_SWIPE_POSITIVE, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->dismiss, EBB_SWIPE_NEGATIVE, FALSE);
  g_signal_connect (self->dismiss, "begin", G_CALLBACK (dismiss_begin_cb), self);
  g_signal_connect (self->dismiss, "update", G_CALLBACK (dismiss_update_cb), self);
  g_signal_connect (self->dismiss, "end", G_CALLBACK (dismiss_end_cb), self);
  g_signal_connect (self->dismiss, "cancel", G_CALLBACK (dismiss_cancel_cb), self);

  self->pan_drag = gtk_gesture_drag_new ();
  g_signal_connect (self->pan_drag, "drag-begin", G_CALLBACK (pan_begin_cb), self);
  g_signal_connect (self->pan_drag, "drag-update", G_CALLBACK (pan_update_cb), self);
  g_signal_connect (self->pan_drag, "drag-end", G_CALLBACK (pan_end_cb), self);
  g_signal_connect (self->pan_drag, "cancel", G_CALLBACK (pan_cancel_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->pan_drag));

  self->zoom_gesture = gtk_gesture_zoom_new ();
  g_signal_connect (self->zoom_gesture, "begin", G_CALLBACK (zoom_begin_cb), self);
  g_signal_connect (self->zoom_gesture, "scale-changed", G_CALLBACK (zoom_scale_cb), self);
  g_signal_connect (self->zoom_gesture, "end", G_CALLBACK (zoom_end_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->zoom_gesture));

  self->click = gtk_gesture_click_new ();
  g_signal_connect (self->click, "released", G_CALLBACK (click_released_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->click));

  self->wheel = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_VERTICAL | GTK_EVENT_CONTROLLER_SCROLL_DISCRETE);
  g_signal_connect (self->wheel, "scroll", G_CALLBACK (wheel_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->wheel);

  self->motion = gtk_event_controller_motion_new ();
  g_signal_connect (self->motion, "motion", G_CALLBACK (motion_cb), self);
  g_signal_connect (self->motion, "leave", G_CALLBACK (leave_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->motion);

  update_counter (self);
  update_actions (self);
}

static void
add_child (GtkBuildable *buildable,
           GtkBuilder   *builder,
           GObject      *child,
           const char   *type)
{
  if (GTK_IS_WIDGET (child) && !type)
    priel_media_viewer_set_chrome (PRIEL_MEDIA_VIEWER (buildable), GTK_WIDGET (child));
  else
    parent_buildable_iface->add_child (buildable, builder, child, type);
}

static void
priel_media_viewer_buildable_init (GtkBuildableIface *iface)
{
  parent_buildable_iface = g_type_interface_peek_parent (iface);
  iface->add_child = add_child;
}

/* ---- public API ---- */

/**
 * priel_media_viewer_new:
 *
 * Creates a new `PrielMediaViewer`.
 *
 * Returns: (transfer floating): the new viewer
 */
GtkWidget *
priel_media_viewer_new (void)
{
  return g_object_new (PRIEL_TYPE_MEDIA_VIEWER, NULL);
}

/**
 * priel_media_viewer_get_model:
 * @self: a viewer
 *
 * Gets the items.
 *
 * Returns: (transfer none) (nullable): the model
 */
GListModel *
priel_media_viewer_get_model (PrielMediaViewer *self)
{
  g_return_val_if_fail (PRIEL_IS_MEDIA_VIEWER (self), NULL);

  return self->model;
}

/**
 * priel_media_viewer_bind_model:
 * @self: a viewer
 * @model: (nullable): the items
 * @create_widget_func: (nullable) (scope notified) (closure user_data) (destroy user_data_free_func): makes the widget for an item
 * @user_data: data for @create_widget_func
 * @user_data_free_func: frees @user_data
 *
 * Binds the items and the function that makes a widget for one of them.
 *
 * The viewer closes if it is open.
 */
void
priel_media_viewer_bind_model (PrielMediaViewer                *self,
                               GListModel                      *model,
                               PrielMediaViewerCreateWidgetFunc create_widget_func,
                               gpointer                         user_data,
                               GDestroyNotify                   user_data_free_func)
{
  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));
  g_return_if_fail (model == NULL || G_IS_LIST_MODEL (model));

  g_object_ref (self);
  if (self->open)
    close_now (self);
  if (self->create_free)
    self->create_free (self->create_data);
  self->create_func = create_widget_func;
  self->create_data = user_data;
  self->create_free = user_data_free_func;

  set_model_internal (self, model);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_MODEL]);
  g_object_unref (self);
}

/**
 * priel_media_viewer_set_tile_func:
 * @self: a viewer
 * @tile_func: (nullable) (scope notified) (closure user_data) (destroy user_data_free_func): answers the rect of the thumbnail of an item
 * @user_data: data for @tile_func
 * @user_data_free_func: frees @user_data
 *
 * Sets the function that tells where an item's thumbnail is, in the viewer's coordinates.
 *
 * The item grows out of that rect when the viewer opens and goes back into it when it closes.
 */
void
priel_media_viewer_set_tile_func (PrielMediaViewer        *self,
                                  PrielMediaViewerTileFunc tile_func,
                                  gpointer                 user_data,
                                  GDestroyNotify           user_data_free_func)
{
  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));

  if (self->tile_free)
    self->tile_free (self->tile_data);
  self->tile_func = tile_func;
  self->tile_data = user_data;
  self->tile_free = user_data_free_func;
}

/* The state of an open viewer that has not begun to move: nothing shows yet, the item waits at the
 * start of its grow or its fade. */
static void
begin_open (PrielMediaViewer *self,
            guint             position,
            gboolean          from_func)
{
  GtkRoot *root;

  gtk_widget_set_visible (GTK_WIDGET (self), TRUE);
  self->open = TRUE;
  gtk_widget_set_can_target (GTK_WIDGET (self), TRUE);
  show_position (self, position);
  if (from_func)
    refresh_tile (self);
  self->chrome_before = TRUE;
  set_chrome_state (self, FALSE);
  self->modal = TRUE;
  gtk_accessible_update_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_MODAL, TRUE, -1);

  show_opening (self);

  root = gtk_widget_get_root (GTK_WIDGET (self));
  g_clear_weak_pointer (&self->prev_focus);
  if (root && gtk_root_get_focus (root) && !gtk_widget_is_ancestor (gtk_root_get_focus (root), GTK_WIDGET (self)))
    g_set_weak_pointer (&self->prev_focus, gtk_root_get_focus (root));
  gtk_widget_set_can_focus (GTK_WIDGET (self), TRUE);
  gtk_widget_grab_focus (GTK_WIDGET (self));
}

/**
 * priel_media_viewer_open_at:
 * @self: a viewer
 * @position: the item to show
 *
 * Opens the viewer on an item, growing it out of its tile if there is one.
 */
void
priel_media_viewer_open_at (PrielMediaViewer *self,
                            guint             position)
{
  PrielMediaView to = { 0, 0, 0, 1, 1, 1, 0, 0 };

  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));
  g_return_if_fail (self->model != NULL);

  if (position >= n_items (self)) {
    g_warning ("PrielMediaViewer: position %u is out of range", position);
    return;
  }
  if (self->open) {
    priel_media_viewer_set_position (self, position);
    return;
  }

  begin_open (self, position, TRUE);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_OPEN]);
  start_settle (self, &to, SETTLE_OPEN, 0);
}

/**
 * priel_media_viewer_close:
 * @self: a viewer
 *
 * Closes the viewer, into its tile if there is one.
 */
void
priel_media_viewer_close (PrielMediaViewer *self)
{
  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));

  if (!self->open || (self->anim && self->kind == SETTLE_CLOSE))
    return;
  stop_animation (self);
  self->owner = PRIEL_MEDIA_OWNER_NONE;
  self->pinch_active = FALSE;
  begin_close (self, 0, 0);
}

/**
 * priel_media_viewer_get_open:
 * @self: a viewer
 *
 * Gets whether the viewer is open.
 *
 * Returns: whether it is open
 */
gboolean
priel_media_viewer_get_open (PrielMediaViewer *self)
{
  g_return_val_if_fail (PRIEL_IS_MEDIA_VIEWER (self), FALSE);

  return self->open;
}

/**
 * priel_media_viewer_get_position:
 * @self: a viewer
 *
 * Gets the item that shows.
 *
 * Returns: the position
 */
guint
priel_media_viewer_get_position (PrielMediaViewer *self)
{
  g_return_val_if_fail (PRIEL_IS_MEDIA_VIEWER (self), 0);

  return self->position;
}

/**
 * priel_media_viewer_set_position:
 * @self: a viewer
 * @position: the item to show
 *
 * Shows an item at once, with no motion.
 */
void
priel_media_viewer_set_position (PrielMediaViewer *self,
                                 guint             position)
{
  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));

  if (position >= n_items (self)) {
    g_warning ("PrielMediaViewer: position %u is out of range", position);
    return;
  }
  if (position == self->position && !self->anim && self->owner == PRIEL_MEDIA_OWNER_NONE)
    return;

  stop_animation (self);
  self->owner = PRIEL_MEDIA_OWNER_NONE;
  self->pinch_active = FALSE;
  self->ignore_drag = TRUE;
  if (self->open) {
    show_position (self, position);
    restore_chrome (self);
  } else {
    self->position = position;
    update_counter (self);
    update_actions (self);
  }
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_POSITION]);
}

/**
 * priel_media_viewer_get_chrome:
 * @self: a viewer
 *
 * Gets the app's widget across the bottom of the chrome.
 *
 * Returns: (transfer none) (nullable): the widget
 */
GtkWidget *
priel_media_viewer_get_chrome (PrielMediaViewer *self)
{
  g_return_val_if_fail (PRIEL_IS_MEDIA_VIEWER (self), NULL);

  return self->app_chrome;
}

/**
 * priel_media_viewer_set_chrome:
 * @self: a viewer
 * @chrome: (nullable): the widget
 *
 * Sets the app's widget across the bottom of the chrome.
 */
void
priel_media_viewer_set_chrome (PrielMediaViewer *self,
                               GtkWidget        *chrome)
{
  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));
  g_return_if_fail (chrome == NULL || GTK_IS_WIDGET (chrome));

  if (self->app_chrome == chrome)
    return;
  if (self->app_chrome)
    gtk_widget_unparent (self->app_chrome);
  self->app_chrome = chrome;
  if (chrome)
    gtk_widget_set_parent (chrome, self->chrome);
  gtk_widget_queue_allocate (self->chrome);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CHROME]);
}

/**
 * priel_media_viewer_get_caption:
 * @self: a viewer
 *
 * Gets the text of the caption pill.
 *
 * Returns: (transfer none) (nullable): the caption
 */
const char *
priel_media_viewer_get_caption (PrielMediaViewer *self)
{
  g_return_val_if_fail (PRIEL_IS_MEDIA_VIEWER (self), NULL);

  return self->caption;
}

/**
 * priel_media_viewer_set_caption:
 * @self: a viewer
 * @caption: (nullable): the text, or `NULL` for no pill
 *
 * Sets the text of the caption pill.
 */
void
priel_media_viewer_set_caption (PrielMediaViewer *self,
                                const char       *caption)
{
  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));

  if (g_strcmp0 (self->caption, caption) == 0)
    return;
  g_free (self->caption);
  self->caption = g_strdup (caption);
  gtk_label_set_label (GTK_LABEL (self->caption_label), caption ? caption : "");
  gtk_widget_set_visible (self->caption_label, caption != NULL);
  gtk_widget_queue_allocate (self->chrome);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CAPTION]);
}

/**
 * priel_media_viewer_get_zoom:
 * @self: a viewer
 *
 * Gets the zoom now.
 *
 * Returns: the zoom, 1 being fit
 */
double
priel_media_viewer_get_zoom (PrielMediaViewer *self)
{
  g_return_val_if_fail (PRIEL_IS_MEDIA_VIEWER (self), 1);

  return self->v.zoom;
}

/**
 * priel_media_viewer_get_allow_mouse_drag:
 * @self: a viewer
 *
 * Gets whether a drag with the primary mouse button pages and dismisses.
 *
 * Returns: whether a mouse drag works
 */
gboolean
priel_media_viewer_get_allow_mouse_drag (PrielMediaViewer *self)
{
  g_return_val_if_fail (PRIEL_IS_MEDIA_VIEWER (self), FALSE);

  return self->allow_mouse_drag;
}

/**
 * priel_media_viewer_set_allow_mouse_drag:
 * @self: a viewer
 * @allow_mouse_drag: whether a mouse drag works
 *
 * Sets whether a drag with the primary mouse button pages and dismisses.
 */
void
priel_media_viewer_set_allow_mouse_drag (PrielMediaViewer *self,
                                         gboolean          allow_mouse_drag)
{
  g_return_if_fail (PRIEL_IS_MEDIA_VIEWER (self));

  allow_mouse_drag = !!allow_mouse_drag;
  if (self->allow_mouse_drag == allow_mouse_drag)
    return;

  self->allow_mouse_drag = allow_mouse_drag;
  ebb_swipe_tracker_set_mouse_enabled (self->paging, allow_mouse_drag);
  ebb_swipe_tracker_set_mouse_enabled (self->dismiss, allow_mouse_drag);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ALLOW_MOUSE_DRAG]);
}

/* ---- the seam ---- */

void
priel_media_viewer_set_view (PrielMediaViewer     *self,
                             const PrielMediaView *view)
{
  stop_animation (self);
  if (!self->open) {
    begin_open (self, self->position, FALSE);
    stop_animation (self);
    self->fading = FALSE;
  }
  self->v = *view;
  clear_neighbours (self);
  apply_view (self);
}

void
priel_media_viewer_get_view (PrielMediaViewer *self,
                             PrielMediaView   *view)
{
  *view = self->v;
}

void
priel_media_viewer_set_chrome_visible (PrielMediaViewer *self,
                                       gboolean          visible)
{
  self->chrome_before = visible;
  set_chrome_state (self, visible);
}

gboolean
priel_media_viewer_get_chrome_visible (PrielMediaViewer *self)
{
  return self->chrome_visible;
}

void
priel_media_viewer_set_tile_rect (PrielMediaViewer      *self,
                                  const graphene_rect_t *rect)
{
  self->have_tile = rect != NULL;
  if (rect)
    self->tile = *rect;
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

PrielMediaOwner
priel_media_viewer_get_owner (PrielMediaViewer *self)
{
  return self->owner;
}

guint
priel_media_viewer_get_haptic_count (PrielMediaViewer *self,
                                     EbbHapticEvent    event)
{
  return self->haptic_count[event];
}

void
priel_media_viewer_get_motion (PrielMediaViewer *self,
                               PrielMediaMotion *motion)
{
  *motion = self->motion_info;
  motion->running = self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING;
}

GtkWidget *
priel_media_viewer_get_item_widget (PrielMediaViewer *self,
                                    int               slot)
{
  return slot >= -1 && slot <= 1 ? self->items[slot + 1] : NULL;
}

EbbSwipeTracker *
priel_media_viewer_get_tracker (PrielMediaViewer *self,
                                PrielMediaOwner   owner)
{
  return owner == PRIEL_MEDIA_OWNER_DISMISS ? self->dismiss : self->paging;
}

const char *
priel_media_viewer_get_description (PrielMediaViewer *self)
{
  return self->description;
}

gboolean
priel_media_viewer_get_modal (PrielMediaViewer *self)
{
  return self->modal;
}

gboolean
priel_media_viewer_get_action_enabled (PrielMediaViewer *self,
                                       const char       *name)
{
  static const char *const names[] = { "viewer.close", "viewer.previous", "viewer.first", "viewer.next",
                                       "viewer.last", "viewer.zoom-in", "viewer.zoom-out", "viewer.zoom-reset" };

  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    if (g_str_equal (names[i], name))
      return self->action_enabled[i];
  g_return_val_if_reached (FALSE);
}

void
priel_media_viewer_get_item_rects (PrielMediaViewer *self,
                                   graphene_rect_t  *picture,
                                   graphene_rect_t  *clip)
{
  gboolean has_clip = FALSE;

  slot_rect (self, 1, picture, clip, &has_clip);
  if (!has_clip)
    graphene_rect_init (clip, 0, 0, area_w (self), area_h (self));
}
