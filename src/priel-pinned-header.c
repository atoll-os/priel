/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-pinned-header-private.h"

#include <adwaita.h>
#include <math.h>

#include "priel-scroll-view-private.h"
#include "priel-stylesheet-private.h"

/**
 * PrielPinnedHeader:
 *
 * A wrapper that holds the header of the section at the top of a [class@Gtk.ListView] in place
 * while the rows of its section pass under it, and lets the next section's header push it out.
 *
 * Put the app's list view into a `PrielPinnedHeader` and put that into the scrolled window. The
 * app keeps its model and its header factory. The pinned header is a second list view that runs
 * the list's own header factory, so it is the same widget, with the same handlers, in the same
 * place. The block draws nothing of its own but a line under the header while rows pass beneath
 * it, the stock undershoot.
 *
 * Use it for a long list in groups whose group matters while reading: contacts by letter, a call
 * log or messages by day, files by date, a timetable by line. Do not use it for a list of three
 * sections of two rows, or any list whose sections are mostly shorter than half a view: the
 * header would change with every flick and hold nothing. Do not use it on a boxed page.
 *
 * The list must be a vertical `GtkListView` whose model is a [iface@Gtk.SectionModel] and whose
 * header factory is a [class@Gtk.SignalListItemFactory]. If it is not, nothing is pinned and
 * the list behaves as it does without the wrapper. Keep a header short, a line of text at most
 * with a control beside it: the pinned header takes no focus, so a text entry in it cannot be
 * typed into, and a header taller than half the view is not pinned. A header that shows `start`
 * or `end` of its [class@Gtk.ListHeader] shows other numbers while it is pinned. One wrapper per
 * list.
 *
 * Put the wrapper directly into a [class@Priel.ScrollView] or a [class@Gtk.ScrolledWindow], and
 * the list into the wrapper. An [class@Adw.ClampScrollable] may stand between the two.
 *
 * With [class@Priel.SectionSheet] a tap on a header can open a sheet with all the sections.
 *
 * # CSS nodes
 *
 * ```
 * pinned-header
 * ├── listview[.…]
 * ├── listview.pinned[.…]
 * │   ╰── header
 * ╰── undershoot.top
 * ```
 *
 * The first `listview` is the app's list. The second is the pinned copy, with the list's style
 * classes and `pinned`. The `undershoot` node is the line under a pinned header.
 *
 * # Accessibility
 *
 * `PrielPinnedHeader` uses the `GTK_ACCESSIBLE_ROLE_GENERIC` role. The pinned copy is hidden from
 * assistive technology, because the list's own header carries the semantics, and nothing is
 * announced when the pinned section changes.
 */

#define WARN_MODEL (1 << 0)
#define WARN_FACTORY (1 << 1)
#define WARN_SIGNAL_FACTORY (1 << 2)
#define WARN_ORIENTATION (1 << 3)
#define WARN_GRANDCHILD (1 << 4)

struct _PrielPinnedHeader
{
  GtkWidget parent_instance;

  GtkListView *child;
  gboolean     jumping;
  guint        jump_to;
  gint64       drift; /* how far the last header's item was from where GTK said it is */
  GtkWidget   *copy;
  GtkWidget   *cue;

  GtkSliceListModel *slice;
  GtkNoSelection    *selection;

  GtkAdjustment *hadjustment;
  GtkAdjustment *vadjustment;
  guint          hscroll_policy;
  guint          vscroll_policy;
  GBinding      *bindings[4];

  GtkListItemFactory *factory;
  GtkSelectionModel  *model;
  GHashTable         *live; /* the child of a bound GtkListHeader -> the GtkListHeader */

  GtkWidget *focus_root;
  gulong     focus_handler;
  gboolean   focus_moved;
  int        width, allocated_height;

  guint    warned;
  gboolean slice_set;
  guint    shown_start;
  guint    shown_end;

  /* What the last allocation made of the scroll position. */
  gboolean pinned;
  guint    start;
  guint    end;
  int      offset;
  int      height;
  int      strip;
  int      cue_height;
  double   carry;
};

enum {
  PROP_0,
  PROP_CHILD,
  PROP_HADJUSTMENT,
  PROP_VADJUSTMENT,
  PROP_HSCROLL_POLICY,
  PROP_VSCROLL_POLICY,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

static GtkBuildableIface *parent_buildable_iface;

static void priel_pinned_header_buildable_init (GtkBuildableIface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielPinnedHeader, priel_pinned_header, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_SCROLLABLE, NULL) G_IMPLEMENT_INTERFACE (GTK_TYPE_BUILDABLE, priel_pinned_header_buildable_init))

static void
warn_once (PrielPinnedHeader *self,
           guint              bit,
           const char        *message)
{
  if (self->warned & bit)
    return;

  self->warned |= bit;
  g_warning ("PrielPinnedHeader: %s, so nothing is pinned", message);
}

static gboolean
top_of (PrielPinnedHeader *self,
        GtkWidget         *widget,
        int               *top,
        int               *bottom)
{
  graphene_rect_t bounds;

  if (!gtk_widget_compute_bounds (widget, GTK_WIDGET (self), &bounds))
    return FALSE;

  if (top)
    *top = (int) lroundf (graphene_rect_get_y (&bounds));
  if (bottom)
    *bottom = (int) lroundf (graphene_rect_get_y (&bounds) + graphene_rect_get_height (&bounds));
  return TRUE;
}

static GtkListHeader *
header_of (PrielPinnedHeader *self,
           GtkWidget         *widget)
{
  GtkWidget *inner = gtk_widget_get_first_child (widget);

  if (!inner || gtk_widget_get_parent (inner) != widget)
    return NULL;

  return g_hash_table_lookup (self->live, inner);
}

static void
header_bind (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
             GtkListHeader                    *header,
             PrielPinnedHeader                *self)
{
  GtkWidget *inner = gtk_list_header_get_child (header);

  if (inner)
    g_hash_table_insert (self->live, inner, header);
}

/* Where the section of HEADER begins and ends in the list's model.
 *
 * GtkListHeader:start and :end stay behind when rows come or go above a header that is shown already
 * (GTK 4.24.2, docs/design/pinned-header.md, "Where the position comes from"). Its item is right. It is
 * nearly always where the header says, or a few rows from where the last one was found. */
static void
section_of (PrielPinnedHeader *self,
            GtkListHeader     *header,
            guint             *start,
            guint             *end)
{
  GtkSelectionModel *selection = gtk_list_view_get_model (self->child);
  GListModel        *model = G_LIST_MODEL (selection);
  gpointer           item = gtk_list_header_get_item (header);
  guint              n = model ? g_list_model_get_n_items (model) : 0;
  gint64             from = (gint64) gtk_list_header_get_start (header) + self->drift;

  *start = gtk_list_header_get_start (header);
  *end = gtk_list_header_get_end (header);
  if (!item || !n || !GTK_IS_SECTION_MODEL (model))
    return;

  from = CLAMP (from, 0, (gint64) n - 1);
  for (gint64 away = 0; away < n; away++) {
    for (int side = away ? -1 : 1; side <= 1; side += 2) {
      gint64 at = from + side * away;
      g_autoptr (GObject) there = at >= 0 && at < n ? g_list_model_get_item (model, (guint) at) : NULL;

      if (there == item) {
        self->drift = at - *start;
        gtk_section_model_get_section (GTK_SECTION_MODEL (model), (guint) at, start, end);
        return;
      }
    }
  }
}

static gboolean
is_header (gpointer key G_GNUC_UNUSED,
           gpointer     value,
           gpointer     header)
{
  return value == header;
}

static void
header_unbind (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
               GtkListHeader                    *header,
               PrielPinnedHeader                *self)
{
  /* By the header: the app's own unbind may have taken the child out already. */
  g_hash_table_foreach_remove (self->live, is_header, header);
}

static void
adjustment_changed (GtkAdjustment *adjustment G_GNUC_UNUSED,
                    PrielPinnedHeader        *self)
{
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
model_changed (GListModel *model  G_GNUC_UNUSED,
               guint position     G_GNUC_UNUSED,
               guint removed      G_GNUC_UNUSED,
               guint added        G_GNUC_UNUSED,
               PrielPinnedHeader *self)
{
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
sections_changed (GtkSectionModel *model G_GNUC_UNUSED,
                  guint position         G_GNUC_UNUSED,
                  guint n_items          G_GNUC_UNUSED,
                  PrielPinnedHeader     *self)
{
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
set_vadjustment (PrielPinnedHeader *self,
                 GtkAdjustment     *adjustment)
{
  if (self->vadjustment == adjustment)
    return;

  if (self->vadjustment) {
    g_signal_handlers_disconnect_by_func (self->vadjustment, adjustment_changed, self);
    g_object_unref (self->vadjustment);
  }
  self->vadjustment = adjustment ? g_object_ref_sink (adjustment) : NULL;
  if (adjustment) {
    g_signal_connect (adjustment, "value-changed", G_CALLBACK (adjustment_changed), self);
    g_signal_connect (adjustment, "changed", G_CALLBACK (adjustment_changed), self);
  }
  gtk_widget_queue_allocate (GTK_WIDGET (self));
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_VADJUSTMENT]);
}

static void
set_hadjustment (PrielPinnedHeader *self,
                 GtkAdjustment     *adjustment)
{
  if (self->hadjustment == adjustment)
    return;

  if (self->hadjustment) {
    g_signal_handlers_disconnect_by_func (self->hadjustment, adjustment_changed, self);
    g_object_unref (self->hadjustment);
  }
  self->hadjustment = adjustment ? g_object_ref_sink (adjustment) : NULL;
  if (adjustment) {
    g_signal_connect (adjustment, "value-changed", G_CALLBACK (adjustment_changed), self);
    g_signal_connect (adjustment, "changed", G_CALLBACK (adjustment_changed), self);
  }
  gtk_widget_queue_allocate (GTK_WIDGET (self));
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_HADJUSTMENT]);
}

static void child_header_factory_changed (GObject *object, GParamSpec *pspec, PrielPinnedHeader *self);

/* The list hands a new factory to every header widget it has, so headers bound before the wrapper
 * listened are bound again. The two notifications this causes are ours and are blocked. */
static void
rebind_headers (PrielPinnedHeader *self)
{
  GtkListItemFactory *factory = gtk_list_view_get_header_factory (self->child);

  if (!factory)
    return;

  g_object_ref (factory);
  g_signal_handlers_block_by_func (self->child, child_header_factory_changed, self);
  gtk_list_view_set_header_factory (self->child, NULL);
  gtk_list_view_set_header_factory (self->child, factory);
  g_signal_handlers_unblock_by_func (self->child, child_header_factory_changed, self);
  g_object_unref (factory);
}

static void
disconnect_factory (PrielPinnedHeader *self)
{
  if (self->factory) {
    g_signal_handlers_disconnect_by_func (self->factory, header_bind, self);
    g_signal_handlers_disconnect_by_func (self->factory, header_unbind, self);
    g_clear_object (&self->factory);
  }
  g_hash_table_remove_all (self->live);
}

static void
connect_factory (PrielPinnedHeader *self)
{
  GtkListItemFactory *factory = gtk_list_view_get_header_factory (self->child);

  disconnect_factory (self);

  if (GTK_IS_SIGNAL_LIST_ITEM_FACTORY (factory)) {
    self->factory = g_object_ref (factory);
    g_signal_connect_after (factory, "bind", G_CALLBACK (header_bind), self);
    g_signal_connect (factory, "unbind", G_CALLBACK (header_unbind), self);
  }

  gtk_list_view_set_header_factory (GTK_LIST_VIEW (self->copy), factory);
}

static void
child_header_factory_changed (GObject *object    G_GNUC_UNUSED,
                              GParamSpec *pspec  G_GNUC_UNUSED,
                              PrielPinnedHeader *self)
{
  connect_factory (self);
  rebind_headers (self);
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
disconnect_model (PrielPinnedHeader *self)
{
  if (!self->model)
    return;

  g_signal_handlers_disconnect_by_func (self->model, model_changed, self);
  g_signal_handlers_disconnect_by_func (self->model, sections_changed, self);
  g_clear_object (&self->model);
}

static void
child_model_changed (GObject *object    G_GNUC_UNUSED,
                     GParamSpec *pspec  G_GNUC_UNUSED,
                     PrielPinnedHeader *self)
{
  GtkSelectionModel *model = gtk_list_view_get_model (self->child);

  disconnect_model (self);
  if (model) {
    self->model = g_object_ref (model);
    g_signal_connect (model, "items-changed", G_CALLBACK (model_changed), self);
    if (GTK_IS_SECTION_MODEL (model))
      g_signal_connect (model, "sections-changed", G_CALLBACK (sections_changed), self);
  }

  gtk_slice_list_model_set_model (self->slice, model ? G_LIST_MODEL (model) : NULL);
  self->slice_set = FALSE;
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
child_classes_changed (GObject *object    G_GNUC_UNUSED,
                       GParamSpec *pspec  G_GNUC_UNUSED,
                       PrielPinnedHeader *self)
{
  g_auto (GStrv) classes = gtk_widget_get_css_classes (GTK_WIDGET (self->child));
  g_autoptr (GStrvBuilder) builder = g_strv_builder_new ();
  g_auto (GStrv) all = NULL;

  g_strv_builder_addv (builder, (const char **) classes);
  g_strv_builder_add (builder, "pinned");
  all = g_strv_builder_end (builder);
  gtk_widget_set_css_classes (self->copy, (const char **) all);
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static GtkWidget *
first_header (PrielPinnedHeader *self,
              GtkWidget         *list)
{
  for (GtkWidget *c = gtk_widget_get_first_child (list); c; c = gtk_widget_get_next_sibling (c)) {
    if (header_of (self, c))
      return c;
  }
  return NULL;
}

static void
unpin (PrielPinnedHeader *self)
{
  self->pinned = FALSE;
  self->strip = 0;
  self->offset = 0;
  gtk_widget_set_child_visible (self->copy, FALSE);
  gtk_widget_set_child_visible (self->cue, FALSE);
}

static gboolean
usable (PrielPinnedHeader *self)
{
  GtkSelectionModel  *model = gtk_list_view_get_model (self->child);
  GtkListItemFactory *factory = gtk_list_view_get_header_factory (self->child);

  /* No model yet, so no rows. */
  if (!model)
    return FALSE;
  if (!GTK_IS_SECTION_MODEL (model)) {
    warn_once (self, WARN_MODEL, "the list's model is not a GtkSectionModel");
    return FALSE;
  }
  if (!factory) {
    warn_once (self, WARN_FACTORY, "the list has no header factory");
    return FALSE;
  }
  if (!GTK_IS_SIGNAL_LIST_ITEM_FACTORY (factory)) {
    warn_once (self, WARN_SIGNAL_FACTORY, "the header factory is not a GtkSignalListItemFactory");
    return FALSE;
  }
  if (gtk_orientable_get_orientation (GTK_ORIENTABLE (self->child)) != GTK_ORIENTATION_VERTICAL) {
    warn_once (self, WARN_ORIENTATION, "the list is horizontal");
    return FALSE;
  }
  if (self->hadjustment &&
      gtk_adjustment_get_upper (self->hadjustment) > gtk_adjustment_get_page_size (self->hadjustment))
    return FALSE;

  return TRUE;
}

/* The header widget the copy built, or NULL while it has none. */
static GtkWidget *
copy_header (PrielPinnedHeader *self)
{
  return first_header (self, self->copy);
}

static void
place_copy (PrielPinnedHeader *self,
            int                width,
            int                y)
{
  GtkAdjustment *adjustment = gtk_scrollable_get_vadjustment (GTK_SCROLLABLE (self->copy));
  g_autoptr (GskTransform) transform = gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (0, y));

  gtk_widget_allocate (self->copy, width, self->height, -1, gsk_transform_ref (transform));

  /* A list view anchors on a row, which puts its header out of view. */
  if (adjustment && gtk_adjustment_get_value (adjustment) != 0) {
    gtk_adjustment_set_value (adjustment, 0);
    gtk_widget_allocate (self->copy, width, self->height, -1, gsk_transform_ref (transform));
  }
}

/* Steps 2 to 7 of "Where the position comes from". FALSE when nothing is pinned. */
static gboolean
pin (PrielPinnedHeader *self,
     int                width,
     int                height)
{
  GtkWidget     *list = GTK_WIDGET (self->child);
  GtkWidget     *t, *h, *n, *header;
  GtkListHeader *live;
  int            top, bottom, y, cue_min;

  if (!usable (self))
    return FALSE;

  for (t = gtk_widget_get_first_child (list); t; t = gtk_widget_get_next_sibling (t)) {
    if (gtk_widget_get_child_visible (t) && top_of (self, t, NULL, &bottom) && bottom > 0)
      break;
  }

  for (h = t; h && !header_of (self, h); h = gtk_widget_get_prev_sibling (h))
    ;
  if (!h)
    return FALSE;

  if (gtk_widget_get_child_visible (h) && top_of (self, h, &top, NULL) && top >= 0)
    return FALSE;

  live = header_of (self, h);
  section_of (self, live, &self->start, &self->end);

  if (!self->slice_set || self->shown_start != self->start || self->shown_end != self->end) {
    gtk_slice_list_model_set_offset (self->slice, self->start);
    gtk_slice_list_model_set_size (self->slice, self->end - self->start);
    self->slice_set = TRUE;
    self->shown_start = self->start;
    self->shown_end = self->end;
  }

  header = copy_header (self);
  if (!header) {
    gtk_widget_allocate (self->copy, width, height, -1, NULL);
    header = copy_header (self);
  }
  if (!header)
    return FALSE;

  gtk_widget_measure (header, GTK_ORIENTATION_VERTICAL, width, NULL, &self->height, NULL, NULL);
  if (self->height <= 0 || self->height * 2 > height)
    return FALSE;

  /* A header taller than its copy (a first section whose header carries a large title that the copy
   * leaves out) is pinned when its heading reaches the top, not when its top does. */
  if (gtk_widget_get_child_visible (h) && top_of (self, h, NULL, &bottom) && bottom >= self->height)
    return FALSE;

  y = 0;
  for (n = gtk_widget_get_next_sibling (h); n && !header_of (self, n); n = gtk_widget_get_next_sibling (n))
    ;
  if (n && gtk_widget_get_child_visible (n) && top_of (self, n, &top, NULL))
    y = MIN (0, top - self->height);

  if (self->height + y <= 0)
    return FALSE;

  self->offset = y;
  self->strip = self->height + y;

  self->pinned = TRUE;
  gtk_widget_set_child_visible (self->copy, TRUE);
  place_copy (self, width, y);

  gtk_widget_measure (self->cue, GTK_ORIENTATION_VERTICAL, width, &cue_min, NULL, NULL, NULL);
  self->cue_height = cue_min;
  gtk_widget_set_child_visible (self->cue, TRUE);
  gtk_widget_allocate (self->cue, width, self->cue_height, -1,
                       gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (0, self->strip)));
  return TRUE;
}

/* The copy stays shown from one position to the next. Hiding it in between would unmap it, and an
 * unmap takes the press and the hover from a button in the header. */
static void
update_pin (PrielPinnedHeader *self,
            int                width,
            int                height)
{
  if (!pin (self, width, height))
    unpin (self);
}

/* The row that has the focus. */
static GtkWidget *
focused_row (PrielPinnedHeader *self)
{
  GtkRoot   *root = gtk_widget_get_root (GTK_WIDGET (self));
  GtkWidget *r = root ? gtk_root_get_focus (root) : NULL;

  while (r && gtk_widget_get_parent (r) != GTK_WIDGET (self->child))
    r = gtk_widget_get_parent (r);
  return r;
}

/* Whether the list, which was at its start and has scrolled by MOVED, only anchored on its first
 * row, which hides the first header or a part of it. Allocated for the first time it puts the row's
 * upper edge at the top, and when its size or its content changed (RELAID) it stops anywhere before
 * that. A list that goes to a row the app asked for changes neither, and one that goes to the focus
 * needs the way it went. */
static gboolean
anchored_on_first_row (PrielPinnedHeader *self,
                       double             moved,
                       gboolean           relaid,
                       int                height)
{
  GtkWidget *header = first_header (self, GTK_WIDGET (self->child));
  GtkWidget *row = header ? gtk_widget_get_next_sibling (header) : NULL;
  GtkWidget *focus = self->focus_moved ? focused_row (self) : NULL;
  int        top, bottom;

  if (!row || !gtk_widget_get_child_visible (row) || !top_of (self, row, &top, NULL) || top < 0 || (top > 0 && !relaid))
    return FALSE;
  return !focus || !top_of (self, focus, NULL, &bottom) || bottom + moved <= height;
}

/* Whether ROW is the first one of the list, right under the first header. */
static gboolean
is_first_row (PrielPinnedHeader *self,
              GtkWidget         *row)
{
  GtkWidget *header = first_header (self, GTK_WIDGET (self->child));
  guint      start, end;

  if (!header || gtk_widget_get_next_sibling (header) != row)
    return FALSE;
  section_of (self, header_of (self, header), &start, &end);
  return start == 0;
}

/* A list view scrolls a row that takes the focus to its own upper edge, which is under the
 * header. Move it out. The first row takes the list to its start: what lies above the row there is
 * more than the pinned header is high, by the list's padding and by what the copy leaves out. */
static gboolean
move_focus_out (PrielPinnedHeader *self,
                int                height)
{
  GtkWidget *r = focused_row (self);
  int        top, bottom;
  double     value, start;

  if (!r || !self->pinned || !self->vadjustment || !gtk_widget_get_child_visible (r) ||
      !top_of (self, r, &top, &bottom) || top >= self->height)
    return FALSE;

  value = gtk_adjustment_get_value (self->vadjustment);
  start = gtk_adjustment_get_lower (self->vadjustment);
  if (is_first_row (self, r) && bottom + value - start <= height)
    gtk_adjustment_set_value (self->vadjustment, start);
  else
    gtk_adjustment_set_value (self->vadjustment, value - (self->height - top));
  return TRUE;
}

static void
priel_pinned_header_size_allocate (GtkWidget *widget,
                                   int        width,
                                   int        height,
                                   int        baseline)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (widget);
  double             start_value, upper;
  gboolean           relaid;

  if (!self->child) {
    unpin (self);
    return;
  }

  start_value = self->vadjustment ? gtk_adjustment_get_value (self->vadjustment) : 0;
  upper = self->vadjustment ? gtk_adjustment_get_upper (self->vadjustment) : 0;
  relaid = width != self->width || height != self->allocated_height;
  self->width = width;
  self->allocated_height = height;
  gtk_widget_allocate (GTK_WIDGET (self->child), width, height, baseline, NULL);
  relaid |= self->vadjustment && gtk_adjustment_get_upper (self->vadjustment) != upper;

  /* A list view anchors on its first row when it is allocated at the start, which scrolls the
   * first header out of view. The start stays the start. */
  if (self->vadjustment && !self->jumping && start_value <= gtk_adjustment_get_lower (self->vadjustment) &&
      gtk_adjustment_get_value (self->vadjustment) > start_value &&
      anchored_on_first_row (self, gtk_adjustment_get_value (self->vadjustment) - start_value, relaid, height)) {
    gtk_adjustment_set_value (self->vadjustment, start_value);
    gtk_widget_allocate (GTK_WIDGET (self->child), width, height, baseline, NULL);
  }
  if (self->jumping && self->vadjustment) {
    /* The list scrolled the row into view, wherever that put it; the section's header goes to the
     * top. */
    for (GtkWidget *t = gtk_widget_get_first_child (GTK_WIDGET (self->child)); t; t = gtk_widget_get_next_sibling (t)) {
      GtkListHeader *lh = header_of (self, t);
      int            top;
      guint          start, end;

      if (!lh)
        continue;
      section_of (self, lh, &start, &end);
      if (start == self->jump_to && gtk_widget_get_child_visible (t) && top_of (self, t, &top, NULL) && top != 0) {
        gtk_adjustment_set_value (self->vadjustment, gtk_adjustment_get_value (self->vadjustment) + top);
        gtk_widget_allocate (GTK_WIDGET (self->child), width, height, baseline, NULL);
        break;
      }
    }
  }
  self->jumping = FALSE;
  update_pin (self, width, height);

  if (self->focus_moved) {
    self->focus_moved = FALSE;
    if (move_focus_out (self, height)) {
      gtk_widget_allocate (GTK_WIDGET (self->child), width, height, baseline, NULL);
      update_pin (self, width, height);
    }
  }
}

static void
priel_pinned_header_measure (GtkWidget     *widget,
                             GtkOrientation orientation,
                             int            for_size,
                             int           *minimum,
                             int           *natural,
                             int           *minimum_baseline,
                             int           *natural_baseline)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (widget);

  if (!self->child) {
    *minimum = *natural = 0;
    return;
  }

  gtk_widget_measure (GTK_WIDGET (self->child), orientation, for_size, minimum, natural,
                      minimum_baseline, natural_baseline);
}

static GtkSizeRequestMode
priel_pinned_header_get_request_mode (GtkWidget *widget)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (widget);

  return self->child ? gtk_widget_get_request_mode (GTK_WIDGET (self->child))
                     : GTK_SIZE_REQUEST_CONSTANT_SIZE;
}

static void
priel_pinned_header_compute_expand (GtkWidget *widget,
                                    gboolean  *hexpand,
                                    gboolean  *vexpand)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (widget);

  *hexpand = self->child && gtk_widget_compute_expand (GTK_WIDGET (self->child), GTK_ORIENTATION_HORIZONTAL);
  *vexpand = self->child && gtk_widget_compute_expand (GTK_WIDGET (self->child), GTK_ORIENTATION_VERTICAL);
}

/* Of the pane's translation, the part that stands for value a scrollable child rounded away. The
 * wrapper is inside the pane, so that translation moves it too -- but it is the content's, not the
 * viewport's, and the pinned strip holds a place against the viewport. A band or a bounce is the
 * viewport's and is not in here: there the whole pane leans, the strip with it. */
static double
pane_carry (PrielPinnedHeader *self)
{
  GtkWidget *p = gtk_widget_get_parent (GTK_WIDGET (self));

  while (p != NULL && !PRIEL_IS_SCROLL_VIEW (p))
    p = gtk_widget_get_parent (p);

  return p != NULL ? priel_scroll_view_get_content_carry (PRIEL_SCROLL_VIEW (p), GTK_ORIENTATION_VERTICAL) : 0;
}

static void
priel_pinned_header_snapshot (GtkWidget   *widget,
                              GtkSnapshot *snapshot)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (widget);
  int                width = gtk_widget_get_width (widget);
  int                height = gtk_widget_get_height (widget);
  double             carry = pane_carry (self);
  double             edge;

  if (!self->child)
    return;

  /* Where the strip's lower edge is in the wrapper's own coordinates, so that it lands on the
   * viewport where the layout put it however far the content was carried past it. */
  self->carry = carry;
  edge = self->strip - carry;

  gtk_snapshot_push_clip (snapshot, &GRAPHENE_RECT_INIT (0, edge, width, height - edge));
  gtk_widget_snapshot_child (widget, GTK_WIDGET (self->child), snapshot);
  gtk_snapshot_pop (snapshot);

  if (self->strip > 0) {
    gtk_snapshot_save (snapshot);
    gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (0, (float) -carry));
    gtk_widget_snapshot_child (widget, self->copy, snapshot);
    gtk_widget_snapshot_child (widget, self->cue, snapshot);
    gtk_snapshot_restore (snapshot);
  }
}

static void
focus_widget_changed (GObject           *object,
                      GParamSpec *pspec  G_GNUC_UNUSED,
                      PrielPinnedHeader *self)
{
  GtkWidget *focus = gtk_window_get_focus (GTK_WINDOW (object));

  if (!self->child || !focus)
    return;

  if (focus == GTK_WIDGET (self->child) || gtk_widget_is_ancestor (focus, GTK_WIDGET (self->child))) {
    self->focus_moved = TRUE;
    gtk_widget_queue_allocate (GTK_WIDGET (self));
  }
}

static void
priel_pinned_header_root (GtkWidget *widget)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (widget);
  GtkRoot           *root;

  GTK_WIDGET_CLASS (priel_pinned_header_parent_class)->root (widget);

  root = gtk_widget_get_root (widget);
  if (GTK_IS_WINDOW (root)) {
    self->focus_root = GTK_WIDGET (root);
    self->focus_handler = g_signal_connect (root, "notify::focus-widget",
                                            G_CALLBACK (focus_widget_changed), self);
  }
}

static void
priel_pinned_header_unroot (GtkWidget *widget)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (widget);

  if (self->focus_root) {
    g_clear_signal_handler (&self->focus_handler, self->focus_root);
    self->focus_root = NULL;
  }

  GTK_WIDGET_CLASS (priel_pinned_header_parent_class)->unroot (widget);
}

static void
priel_pinned_header_realize (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_pinned_header_parent_class)->realize (widget);
  priel_stylesheet_add (gtk_widget_get_display (widget), "pinned-header");
}

static void
unbind_scrollable (PrielPinnedHeader *self)
{
  for (guint i = 0; i < G_N_ELEMENTS (self->bindings); i++)
    g_clear_pointer (&self->bindings[i], g_binding_unbind);
}

static void
child_gone (PrielPinnedHeader *self)
{
  GtkWidget *list = GTK_WIDGET (self->child);

  unbind_scrollable (self);
  g_signal_handlers_disconnect_by_func (list, child_header_factory_changed, self);
  g_signal_handlers_disconnect_by_func (list, child_model_changed, self);
  g_signal_handlers_disconnect_by_func (list, child_classes_changed, self);
  disconnect_factory (self);
  disconnect_model (self);
  gtk_list_view_set_header_factory (GTK_LIST_VIEW (self->copy), NULL);
  gtk_slice_list_model_set_model (self->slice, NULL);
  self->slice_set = FALSE;
  unpin (self);
  gtk_widget_unparent (list);
  self->child = NULL;
}

void
priel_pinned_header_set_child (PrielPinnedHeader *self,
                               GtkListView       *child)
{
  g_return_if_fail (PRIEL_IS_PINNED_HEADER (self));
  g_return_if_fail (child == NULL || GTK_IS_LIST_VIEW (child));
  g_return_if_fail (child == NULL || gtk_widget_get_parent (GTK_WIDGET (child)) == NULL);

  if (self->child == child)
    return;

  if (self->child)
    child_gone (self);

  self->child = child;
  if (child) {
    GtkWidget *list = GTK_WIDGET (child);

    gtk_widget_insert_after (list, GTK_WIDGET (self), NULL);

    self->bindings[0] = g_object_bind_property (self, "hadjustment", child, "hadjustment",
                                                G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
    self->bindings[1] = g_object_bind_property (self, "vadjustment", child, "vadjustment",
                                                G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
    self->bindings[2] = g_object_bind_property (self, "hscroll-policy", child, "hscroll-policy",
                                                G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
    self->bindings[3] = g_object_bind_property (self, "vscroll-policy", child, "vscroll-policy",
                                                G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);

    g_signal_connect (child, "notify::header-factory", G_CALLBACK (child_header_factory_changed), self);
    g_signal_connect (child, "notify::model", G_CALLBACK (child_model_changed), self);
    g_signal_connect (child, "notify::css-classes", G_CALLBACK (child_classes_changed), self);

    child_model_changed (G_OBJECT (child), NULL, self);
    child_classes_changed (G_OBJECT (child), NULL, self);
    connect_factory (self);
    rebind_headers (self);
  }

  gtk_widget_queue_resize (GTK_WIDGET (self));
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CHILD]);
}

/**
 * priel_pinned_header_get_child:
 * @self: a pinned header
 *
 * Gets the list.
 *
 * Returns: (transfer none) (nullable): the list
 */
GtkListView *
priel_pinned_header_get_child (PrielPinnedHeader *self)
{
  g_return_val_if_fail (PRIEL_IS_PINNED_HEADER (self), NULL);

  return self->child;
}

GtkWidget *
priel_pinned_header_new (void)
{
  return g_object_new (PRIEL_TYPE_PINNED_HEADER, NULL);
}

gboolean
priel_pinned_header_get_pinned (PrielPinnedHeader *self,
                                guint             *start,
                                guint             *end,
                                int               *offset,
                                int               *height)
{
  g_return_val_if_fail (PRIEL_IS_PINNED_HEADER (self), FALSE);

  if (start)
    *start = self->pinned ? self->start : 0;
  if (end)
    *end = self->pinned ? self->end : 0;
  if (offset)
    *offset = self->pinned ? self->offset : 0;
  if (height)
    *height = self->pinned ? self->height : 0;
  return self->pinned;
}

/**
 * priel_pinned_header_scroll_to_section:
 * @self: a pinned header
 * @position: the position of an item in the list's model
 *
 * Scrolls to the section that @position is in, with the section's header at the top.
 *
 * [method@Gtk.ListView.scroll_to] scrolls only as far as it has to, so a row can end up at the lower
 * edge or under the pinned header. After this call the header is at the top in the next frame, however
 * far away the section is, unless the list ends before. The focus and the selection stay.
 *
 * A position behind the end of the model does nothing.
 */
void
priel_pinned_header_scroll_to_section (PrielPinnedHeader *self,
                                       guint              position)
{
  GtkSelectionModel *model;
  guint              start = 0, end;

  g_return_if_fail (PRIEL_IS_PINNED_HEADER (self));

  model = self->child ? gtk_list_view_get_model (self->child) : NULL;
  if (!model || position >= g_list_model_get_n_items (G_LIST_MODEL (model)))
    return;
  if (GTK_IS_SECTION_MODEL (model))
    gtk_section_model_get_section (GTK_SECTION_MODEL (model), position, &start, &end);

  /* The list anchors on its first row when it is allocated at the start, and the wrapper puts it back.
   * A jump is not that anchoring, so for one allocation the wrapper lets it be. */
  self->jumping = TRUE;
  self->jump_to = start;
  gtk_list_view_scroll_to (self->child, start, GTK_LIST_SCROLL_NONE, NULL);
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

double
priel_pinned_header_get_carry (PrielPinnedHeader *self)
{
  g_return_val_if_fail (PRIEL_IS_PINNED_HEADER (self), 0);

  return self->carry;
}

static void
priel_pinned_header_get_property (GObject    *object,
                                  guint       prop_id,
                                  GValue     *value,
                                  GParamSpec *pspec)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (object);

  switch (prop_id) {
  case PROP_CHILD:
    g_value_set_object (value, self->child);
    break;
  case PROP_HADJUSTMENT:
    g_value_set_object (value, self->hadjustment);
    break;
  case PROP_VADJUSTMENT:
    g_value_set_object (value, self->vadjustment);
    break;
  case PROP_HSCROLL_POLICY:
    g_value_set_enum (value, self->hscroll_policy);
    break;
  case PROP_VSCROLL_POLICY:
    g_value_set_enum (value, self->vscroll_policy);
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_pinned_header_set_property (GObject          *object,
                                  guint             prop_id,
                                  const GValue     *value,
                                  GParamSpec *pspec G_GNUC_UNUSED)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (object);

  switch (prop_id) {
  case PROP_CHILD:
    priel_pinned_header_set_child (self, g_value_get_object (value));
    break;
  case PROP_HADJUSTMENT:
    set_hadjustment (self, g_value_get_object (value));
    break;
  case PROP_VADJUSTMENT:
    set_vadjustment (self, g_value_get_object (value));
    break;
  case PROP_HSCROLL_POLICY:
    if (self->hscroll_policy != (guint) g_value_get_enum (value)) {
      self->hscroll_policy = g_value_get_enum (value);
      gtk_widget_queue_resize (GTK_WIDGET (self));
      g_object_notify_by_pspec (object, pspec);
    }
    break;
  case PROP_VSCROLL_POLICY:
    if (self->vscroll_policy != (guint) g_value_get_enum (value)) {
      self->vscroll_policy = g_value_get_enum (value);
      gtk_widget_queue_resize (GTK_WIDGET (self));
      g_object_notify_by_pspec (object, pspec);
    }
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_pinned_header_dispose (GObject *object)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (object);

  if (self->child)
    child_gone (self);

  g_clear_pointer (&self->copy, gtk_widget_unparent);
  g_clear_pointer (&self->cue, gtk_widget_unparent);
  g_clear_object (&self->slice);
  g_clear_object (&self->selection);
  if (self->vadjustment) {
    g_signal_handlers_disconnect_by_func (self->vadjustment, adjustment_changed, self);
    g_clear_object (&self->vadjustment);
  }
  if (self->hadjustment) {
    g_signal_handlers_disconnect_by_func (self->hadjustment, adjustment_changed, self);
    g_clear_object (&self->hadjustment);
  }

  G_OBJECT_CLASS (priel_pinned_header_parent_class)->dispose (object);
}

static void
priel_pinned_header_finalize (GObject *object)
{
  PrielPinnedHeader *self = PRIEL_PINNED_HEADER (object);

  g_clear_pointer (&self->live, g_hash_table_unref);

  G_OBJECT_CLASS (priel_pinned_header_parent_class)->finalize (object);
}

static void
priel_pinned_header_class_init (PrielPinnedHeaderClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->get_property = priel_pinned_header_get_property;
  object_class->set_property = priel_pinned_header_set_property;
  object_class->dispose = priel_pinned_header_dispose;
  object_class->finalize = priel_pinned_header_finalize;

  widget_class->measure = priel_pinned_header_measure;
  widget_class->size_allocate = priel_pinned_header_size_allocate;
  widget_class->snapshot = priel_pinned_header_snapshot;
  widget_class->get_request_mode = priel_pinned_header_get_request_mode;
  widget_class->compute_expand = priel_pinned_header_compute_expand;
  widget_class->root = priel_pinned_header_root;
  widget_class->unroot = priel_pinned_header_unroot;
  widget_class->realize = priel_pinned_header_realize;

  /**
   * PrielPinnedHeader:child:
   *
   * The list whose section headers are pinned.
   *
   * The wrapper becomes the list's parent. The list's model must be a [iface@Gtk.SectionModel]
   * and its header factory a [class@Gtk.SignalListItemFactory].
   */
  props[PROP_CHILD] = g_param_spec_object ("child", NULL, NULL,
                                           GTK_TYPE_LIST_VIEW,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  g_object_class_install_property (object_class, PROP_CHILD, props[PROP_CHILD]);

  g_object_class_override_property (object_class, PROP_HADJUSTMENT, "hadjustment");
  g_object_class_override_property (object_class, PROP_VADJUSTMENT, "vadjustment");
  g_object_class_override_property (object_class, PROP_HSCROLL_POLICY, "hscroll-policy");
  g_object_class_override_property (object_class, PROP_VSCROLL_POLICY, "vscroll-policy");
  props[PROP_HADJUSTMENT] = g_object_class_find_property (object_class, "hadjustment");
  props[PROP_VADJUSTMENT] = g_object_class_find_property (object_class, "vadjustment");
  props[PROP_HSCROLL_POLICY] = g_object_class_find_property (object_class, "hscroll-policy");
  props[PROP_VSCROLL_POLICY] = g_object_class_find_property (object_class, "vscroll-policy");

  gtk_widget_class_set_css_name (widget_class, "pinned-header");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GENERIC);
}

static void
priel_pinned_header_init (PrielPinnedHeader *self)
{
  self->live = g_hash_table_new (NULL, NULL);
  self->hscroll_policy = GTK_SCROLL_MINIMUM;
  self->vscroll_policy = GTK_SCROLL_MINIMUM;

  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);

  self->slice = gtk_slice_list_model_new (NULL, 0, 0);
  self->selection = gtk_no_selection_new (g_object_ref (G_LIST_MODEL (self->slice)));
  self->copy = gtk_list_view_new (GTK_SELECTION_MODEL (g_object_ref (self->selection)), NULL);
  gtk_widget_add_css_class (self->copy, "pinned");
  gtk_widget_set_can_focus (self->copy, FALSE);
  gtk_accessible_update_state (GTK_ACCESSIBLE (self->copy), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
  gtk_widget_set_child_visible (self->copy, FALSE);
  gtk_widget_set_parent (self->copy, GTK_WIDGET (self));

  self->cue = g_object_new (ADW_TYPE_BIN,
                            "css-name", "undershoot",
                            "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION,
                            "can-target", FALSE,
                            "can-focus", FALSE,
                            NULL);
  gtk_widget_add_css_class (self->cue, "top");
  gtk_widget_set_child_visible (self->cue, FALSE);
  gtk_widget_set_parent (self->cue, GTK_WIDGET (self));
}

static void
priel_pinned_header_add_child (GtkBuildable *buildable,
                               GtkBuilder   *builder,
                               GObject      *child,
                               const char   *type)
{
  if (GTK_IS_LIST_VIEW (child))
    priel_pinned_header_set_child (PRIEL_PINNED_HEADER (buildable), GTK_LIST_VIEW (child));
  else
    parent_buildable_iface->add_child (buildable, builder, child, type);
}

static void
priel_pinned_header_buildable_init (GtkBuildableIface *iface)
{
  parent_buildable_iface = g_type_interface_peek_parent (iface);
  iface->add_child = priel_pinned_header_add_child;
}
