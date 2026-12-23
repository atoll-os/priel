/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-selection-gesture-private.h"

#include <adwaita.h>

#include "priel-adwaita-preset.h"
#include "priel-announce-private.h"
#include "priel-context-bin.h"
#include "priel-scroll-view.h"
#include "priel-selection-check-private.h"

#define _(s) g_dgettext ("priel", s)

/**
 * PrielSelectionGesture:
 *
 * The touch gesture that enters selection mode on a list.
 *
 * Attach it to a `GtkListView` or a `GtkListBox`. A long press by touch on a row enters the mode
 * with that row selected, and the same touch dragged on selects the rows it reaches. The
 * selection stays in the list's own selection: on a `GtkListView` its `GtkSelectionModel`, which
 * must be a `GtkMultiSelection`, on a `GtkListBox` its selected rows, with `selection-mode` `none`
 * outside the mode. The gesture keeps no copy of who is selected.
 *
 * The gesture does not touch the app's header bar. Bind its bars to
 * [property@Priel.SelectionGesture:active] and [property@Priel.SelectionGesture:n-selected]:
 *
 * - the Select button of the header bar: `visible` to `active`, inverted; clicked, it sets
 *   `active` to `TRUE`;
 * - the Cancel button: `visible` to `active`; clicked, it sets `active` to `FALSE`;
 * - the title, a `GtkStack` with a crossfade: its visible child follows `active`, the second
 *   child shows `n-selected`;
 * - a `GtkActionBar` at the bottom: `revealed` to `active`, its actions enabled while
 *   `n-selected` is not 0;
 * - the `AdwNavigationPage`: `can-pop` to `active`, inverted, and its `AdwToolbarView` as the
 *   gesture's [property@Priel.SelectionGesture:key-capture-widget].
 *
 * Put a [class@Priel.SelectionCheck] at the start of every row. A row inside a
 * [class@Priel.ContextBin] opens its menu on a long press, so the app offers a "Select" item in
 * that menu, which sets `active` to `TRUE`.
 *
 * Use it on a list whose items have at least three actions worth doing to several of them at
 * once. Do not use it on a list whose rows are controls, on a navigation list, or on a
 * `GtkGridView`, a `GtkColumnView` or a `GtkFlowBox`. Put the list into a scroll view: without
 * one the drag selects only what is on screen.
 *
 * Leaving the mode unselects every row. Unselecting the last row does not leave it.
 *
 * # CSS nodes
 *
 * The gesture has no node. See [class@Priel.SelectionCheck].
 *
 * # Accessibility
 *
 * The gesture is no widget and has no role. The selected state of each row is the list's own.
 * The gesture announces when the mode opens, when the number of selected items changes and when
 * the mode ends. Every gesture has a key: Ctrl+Space or Shift with a movement key enters,
 * Space toggles, Ctrl+A selects all, Ctrl+Shift+A none, Escape leaves.
 */

/* The strip of the edge scroll, its divisor and the least gap between two haptics of one touch
 * (docs/design/selection-mode.md, S7 and "Haptics"). The strip and the divisor are the stock
 * edge scroll of a rubberband, SCROLL_EDGE_SIZE in gtklistbase.c; the speed stops growing at the
 * edge. */
#define EDGE_STRIP 30
#define EDGE_DIVISOR 3
#define HAPTIC_GAP_MS 100

typedef enum {
  ANNOUNCE_NONE,
  ANNOUNCE_ENTERED,
  ANNOUNCE_COUNT,
  ANNOUNCE_ENDED,
} Announce;

struct _PrielSelectionGesture
{
  GObject parent_instance;

  GtkWidget *list;
  GtkWidget *key_capture;
  gboolean   is_view;
  gboolean   active;
  guint      n_selected;

  GtkEventController *long_press;
  GtkEventController *drag;
  GtkEventController *click;
  GtkEventController *keys;
  GtkEventController *legacy;
  GtkEventController *capture_keys;

  GtkSelectionModel *model;
  gulong             model_handlers[2];
  GtkWidget         *root_obj;
  gulong             focus_handler;
  gboolean           focus_was_in;

  /* the touch */
  gboolean          owned;
  GdkEventSequence *owned_seq;
  GtkWidget        *anchor;
  GtkWidget        *reached;
  gboolean          anchor_state;
  gboolean          changed;
  double            press_x;
  GtkWidget        *scroller;
  double            press_sx, press_sy;
  double            finger_sx, finger_sy;
  gboolean          moved_past;
  guint             tick_id;
  double            last_step;
  gint64            last_haptic_ms;
  guint             haptic_count[EBB_HAPTIC_N_EVENTS];
  EbbHaptics       *haptics;

  /* the click */
  GtkWidget *click_row;
  gboolean   click_ctrl, click_shift;

  gboolean leaving;

  Announce pending;
  guint    announced;
  guint    idle_id;

  guint      guard_id;
  GtkWidget *guard_row;
  gboolean   guard_selected;
};

enum {
  PROP_0,
  PROP_LIST,
  PROP_ACTIVE,
  PROP_N_SELECTED,
  PROP_KEY_CAPTURE_WIDGET,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

G_DEFINE_FINAL_TYPE (PrielSelectionGesture, priel_selection_gesture, G_TYPE_OBJECT)

static void detach (PrielSelectionGesture *self, gboolean alive);

/* ---- the list ---- */

static gboolean
can_select (PrielSelectionGesture *self)
{
  if (!self->list)
    return FALSE;
  if (self->is_view)
    return self->model && GTK_IS_MULTI_SELECTION (self->model);
  return gtk_list_box_get_selection_mode (GTK_LIST_BOX (self->list)) != GTK_SELECTION_SINGLE &&
         gtk_list_box_get_selection_mode (GTK_LIST_BOX (self->list)) != GTK_SELECTION_BROWSE;
}

static guint
count_selected (PrielSelectionGesture *self)
{
  guint n = 0;

  if (!self->list)
    return 0;
  if (self->is_view) {
    if (self->model) {
      GtkBitset *set = gtk_selection_model_get_selection (self->model);

      n = (guint) gtk_bitset_get_size (set);
      gtk_bitset_unref (set);
    }
  } else {
    GList *rows = gtk_list_box_get_selected_rows (GTK_LIST_BOX (self->list));

    n = g_list_length (rows);
    g_list_free (rows);
  }
  return n;
}

static gboolean
row_selected (GtkWidget *row)
{
  return row && (gtk_widget_get_state_flags (row) & GTK_STATE_FLAG_SELECTED);
}

static gboolean
row_ok (PrielSelectionGesture *self,
        GtkWidget             *row)
{
  if (!row || !gtk_widget_get_sensitive (row) || !gtk_widget_get_visible (row))
    return FALSE;
  if (!self->is_view && !gtk_list_box_row_get_selectable (GTK_LIST_BOX_ROW (row)))
    return FALSE;
  return TRUE;
}

static GtkWidget *
direct_child (PrielSelectionGesture *self,
              GtkWidget             *w)
{
  while (w && gtk_widget_get_parent (w) != self->list)
    w = gtk_widget_get_parent (w);
  return w;
}

/* The row under a point in the list's coordinates, or NULL. */
static GtkWidget *
row_at (PrielSelectionGesture *self,
        double                 x,
        double                 y)
{
  GtkWidget *row;

  if (self->is_view) {
    row = direct_child (self, gtk_widget_pick (self->list, x, y, GTK_PICK_DEFAULT));
    if (row == self->list)
      row = NULL;
  } else {
    row = GTK_WIDGET (gtk_list_box_get_row_at_y (GTK_LIST_BOX (self->list), (int) y));
  }
  return row_ok (self, row) ? row : NULL;
}

/* Above the first row or below the last one, the first or the last. */
static GtkWidget *
edge_row (PrielSelectionGesture *self,
          double                 y)
{
  GtkWidget *first = NULL, *last = NULL;
  double     top = G_MAXDOUBLE, bottom = -G_MAXDOUBLE;

  for (GtkWidget *c = gtk_widget_get_first_child (self->list); c; c = gtk_widget_get_next_sibling (c)) {
    graphene_rect_t b;

    if (!self->is_view && !GTK_IS_LIST_BOX_ROW (c))
      continue;
    if (!row_ok (self, c) || !gtk_widget_compute_bounds (c, self->list, &b))
      continue;
    if (b.origin.y < top) {
      top = b.origin.y;
      first = c;
    }
    if (b.origin.y + b.size.height > bottom) {
      bottom = b.origin.y + b.size.height;
      last = c;
    }
  }
  if (first && y < top)
    return first;
  if (last && y >= bottom)
    return last;
  return NULL;
}

static GtkWidget *
target_row (PrielSelectionGesture *self,
            double                 x,
            double                 y)
{
  GtkWidget *row = row_at (self, x, y);

  return row ? row : edge_row (self, y);
}

static void
set_anchor (PrielSelectionGesture *self,
            GtkWidget             *row)
{
  if (self->anchor)
    g_object_remove_weak_pointer (G_OBJECT (self->anchor), (gpointer *) &self->anchor);
  self->anchor = row;
  if (row)
    g_object_add_weak_pointer (G_OBJECT (row), (gpointer *) &self->anchor);
}

static void
set_reached (PrielSelectionGesture *self,
             GtkWidget             *row)
{
  if (self->reached)
    g_object_remove_weak_pointer (G_OBJECT (self->reached), (gpointer *) &self->reached);
  self->reached = row;
  if (row)
    g_object_add_weak_pointer (G_OBJECT (row), (gpointer *) &self->reached);
}

/* A new anchor starts a new range. */
static void
start_range (PrielSelectionGesture *self,
             GtkWidget             *row)
{
  set_anchor (self, row);
  set_reached (self, NULL);
}

static void
view_action (PrielSelectionGesture *self,
             GtkWidget             *row,
             gboolean               extend)
{
  /* list.select-item stays disabled except inside the gesture's own calls (finding 7). */
  gtk_widget_action_set_enabled (self->list, "list.select-item", TRUE);
  gtk_widget_activate_action (row, "listitem.select", "(bb)", TRUE, extend);
  gtk_widget_action_set_enabled (self->list, "list.select-item", FALSE);
}

static void
toggle_row (PrielSelectionGesture *self,
            GtkWidget             *row)
{
  gboolean was = row_selected (row);

  if (self->is_view) {
    view_action (self, row, FALSE);
  } else if (was) {
    gtk_list_box_unselect_row (GTK_LIST_BOX (self->list), GTK_LIST_BOX_ROW (row));
  } else {
    gtk_list_box_select_row (GTK_LIST_BOX (self->list), GTK_LIST_BOX_ROW (row));
  }
  start_range (self, row);
}

static void
set_row (PrielSelectionGesture *self,
         GtkWidget             *row,
         gboolean               want)
{
  if (row_selected (row) != want)
    toggle_row (self, row);
  else
    start_range (self, row);
}

/* Every row between the anchor and ROW takes the anchor's state. */
static void
range_to (PrielSelectionGesture *self,
          GtkWidget             *row)
{
  if (self->is_view) {
    view_action (self, row, TRUE);
  } else {
    int from = gtk_list_box_row_get_index (GTK_LIST_BOX_ROW (self->anchor));
    int to = gtk_list_box_row_get_index (GTK_LIST_BOX_ROW (row));

    for (int i = MIN (from, to); i <= MAX (from, to); i++) {
      GtkListBoxRow *r = gtk_list_box_get_row_at_index (GTK_LIST_BOX (self->list), i);

      if (!r || !row_ok (self, GTK_WIDGET (r)))
        continue;
      if (self->anchor_state)
        gtk_list_box_select_row (GTK_LIST_BOX (self->list), r);
      else
        gtk_list_box_unselect_row (GTK_LIST_BOX (self->list), r);
    }
  }
}

/* ---- haptics ---- */

static void
fire_haptic (PrielSelectionGesture *self,
             EbbHapticEvent         event)
{
  self->haptic_count[event]++;

  if (!self->haptics) {
    GApplication *app = g_application_get_default ();
    const char   *id = app ? g_application_get_application_id (app) : NULL;

    self->haptics = ebb_haptics_new (id ? id : "eu.jumplink.Priel", priel_adwaita_haptic_names (), NULL);
  }
  ebb_haptics_fire (self->haptics, event);
}

/* At most one per touch every HAPTIC_GAP_MS: the rows change silently otherwise. */
static void
selection_haptic (PrielSelectionGesture *self,
                  gint64                 time_ms)
{
  if (time_ms - self->last_haptic_ms < HAPTIC_GAP_MS)
    return;
  self->last_haptic_ms = time_ms;
  fire_haptic (self, EBB_HAPTIC_SELECTION);
}

/* ---- announcements ---- */

static gboolean
announce_idle_cb (gpointer data)
{
  PrielSelectionGesture *self = data;
  Announce               what = self->pending;
  guint                  n = count_selected (self);
  char                  *message = NULL;

  self->idle_id = 0;
  self->pending = ANNOUNCE_NONE;
  if (!self->list)
    return G_SOURCE_REMOVE;

  switch (what) {
  case ANNOUNCE_ENTERED:
    /* Translators: Read by screen readers when a list enters selection mode. %u is the number of selected items and can be 0 */
    message = g_strdup_printf (g_dngettext ("priel", "Selection mode, %u item selected", "Selection mode, %u items selected", n), n);
    self->announced = n;
    break;
  case ANNOUNCE_COUNT:
    if (!self->active || n == self->announced)
      break;
    /* Translators: Read by screen readers when the number of selected items changes while a list is in selection mode. %u can be 0 */
    message = g_strdup_printf (g_dngettext ("priel", "%u item selected", "%u items selected", n), n);
    self->announced = n;
    break;
  case ANNOUNCE_ENDED:
    /* Translators: Read by screen readers when a list leaves selection mode */
    message = g_strdup (_ ("Selection mode ended"));
    self->announced = 0;
    break;
  default:
    break;
  }
  if (message) {
    priel_announce (GTK_ACCESSIBLE (self->list), message, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
    g_free (message);
  }
  return G_SOURCE_REMOVE;
}

static void
schedule_announce (PrielSelectionGesture *self,
                   Announce               what)
{
  if (what == ANNOUNCE_COUNT && self->pending != ANNOUNCE_NONE)
    return;
  self->pending = what;
  if (!self->idle_id)
    self->idle_id = g_idle_add (announce_idle_cb, self);
}

/* ---- the mode ---- */

static void
update_count (PrielSelectionGesture *self)
{
  guint n = self->active ? count_selected (self) : 0;

  if (n == self->n_selected)
    return;
  self->n_selected = n;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_N_SELECTED]);
  if (self->active && !self->owned)
    schedule_announce (self, ANNOUNCE_COUNT);
}

static void
apply_active (PrielSelectionGesture *self,
              gboolean               on)
{
  if (self->active == on)
    return;

  g_object_freeze_notify (G_OBJECT (self));
  self->active = on;
  update_count (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ACTIVE]);
  g_object_thaw_notify (G_OBJECT (self));
  schedule_announce (self, on ? ANNOUNCE_ENTERED : ANNOUNCE_ENDED);
}

static void
enter_mode (PrielSelectionGesture *self)
{
  if (self->active || !can_select (self))
    return;
  if (self->is_view)
    apply_active (self, TRUE);
  else
    gtk_list_box_set_selection_mode (GTK_LIST_BOX (self->list), GTK_SELECTION_MULTIPLE);
}

static void
end_touch (PrielSelectionGesture *self)
{
  if (!self->owned)
    return;
  self->owned = FALSE;
  self->owned_seq = NULL;
  if (self->tick_id) {
    gtk_widget_remove_tick_callback (self->list, self->tick_id);
    self->tick_id = 0;
  }
  update_count (self);
  if (self->active)
    schedule_announce (self, ANNOUNCE_COUNT);
}

static void
leave_mode (PrielSelectionGesture *self)
{
  if (!self->active || !self->list)
    return;

  g_object_freeze_notify (G_OBJECT (self));
  self->leaving = TRUE;
  end_touch (self);
  if (self->is_view) {
    if (self->model)
      gtk_selection_model_unselect_all (self->model);
    apply_active (self, FALSE);
  } else {
    gtk_list_box_set_selection_mode (GTK_LIST_BOX (self->list), GTK_SELECTION_NONE);
    apply_active (self, FALSE);
  }
  set_anchor (self, NULL);
  set_reached (self, NULL);
  self->leaving = FALSE;
  g_object_thaw_notify (G_OBJECT (self));
}

static void
select_all (PrielSelectionGesture *self)
{
  if (!can_select (self))
    return;
  g_object_freeze_notify (G_OBJECT (self));
  enter_mode (self);
  if (self->is_view)
    gtk_selection_model_select_all (self->model);
  else
    gtk_list_box_select_all (GTK_LIST_BOX (self->list));
  update_count (self);
  g_object_thaw_notify (G_OBJECT (self));
}

static void
unselect_all (PrielSelectionGesture *self)
{
  if (!self->active)
    return;
  if (self->is_view)
    gtk_selection_model_unselect_all (self->model);
  else
    gtk_list_box_unselect_all (GTK_LIST_BOX (self->list));
  update_count (self);
}

/* The list's own selection changed, by us or by the app. */
static void
selection_changed (PrielSelectionGesture *self)
{
  g_object_freeze_notify (G_OBJECT (self));
  if (self->is_view && !self->active && !self->leaving && can_select (self) && count_selected (self) > 0)
    apply_active (self, TRUE);
  update_count (self);
  g_object_thaw_notify (G_OBJECT (self));
}

static void
selection_mode_cb (PrielSelectionGesture *self)
{
  GtkSelectionMode mode = gtk_list_box_get_selection_mode (GTK_LIST_BOX (self->list));

  apply_active (self, mode == GTK_SELECTION_MULTIPLE);
  update_count (self);
}

static void
model_items_cb (PrielSelectionGesture *self)
{
  update_count (self);
}

static void
rewire_model (PrielSelectionGesture *self)
{
  GtkSelectionModel *model = gtk_list_view_get_model (GTK_LIST_VIEW (self->list));

  if (model == self->model)
    return;
  if (self->model) {
    g_signal_handler_disconnect (self->model, self->model_handlers[0]);
    g_signal_handler_disconnect (self->model, self->model_handlers[1]);
    g_object_remove_weak_pointer (G_OBJECT (self->model), (gpointer *) &self->model);
  }
  self->model = model;
  if (model) {
    g_object_add_weak_pointer (G_OBJECT (model), (gpointer *) &self->model);
    self->model_handlers[0] = g_signal_connect_swapped (model, "selection-changed", G_CALLBACK (selection_changed), self);
    self->model_handlers[1] = g_signal_connect_swapped (model, "items-changed", G_CALLBACK (model_items_cb), self);
  }
  if (self->active && !can_select (self))
    apply_active (self, FALSE);
  selection_changed (self);
}

/* ---- the touch ---- */

static gint64
now_ms (void)
{
  return g_get_monotonic_time () / 1000;
}

static gboolean
to_scroller (PrielSelectionGesture *self,
             double                 x,
             double                 y,
             double                *sx,
             double                *sy)
{
  graphene_point_t out;

  if (!self->scroller || !gtk_widget_compute_point (self->list, self->scroller, &GRAPHENE_POINT_INIT (x, y), &out))
    return FALSE;
  *sx = out.x;
  *sy = out.y;
  return TRUE;
}

static GtkAdjustment *
scroller_adjustment (PrielSelectionGesture *self)
{
  if (PRIEL_IS_SCROLL_VIEW (self->scroller))
    return priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (self->scroller));
  return gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scroller));
}

static GtkWidget *
find_scroller (PrielSelectionGesture *self)
{
  for (GtkWidget *w = gtk_widget_get_parent (self->list); w; w = gtk_widget_get_parent (w))
    if (PRIEL_IS_SCROLL_VIEW (w) || GTK_IS_SCROLLED_WINDOW (w))
      return w;
  return NULL;
}

static void
focus_row (GtkWidget *row)
{
  gtk_widget_grab_focus (row);
}

/* The finger came back over rows it had taken: they return to the opposite of the anchor's state. */
static void
retreat (PrielSelectionGesture *self,
         GtkWidget             *row)
{
  graphene_rect_t a, o, n;
  double          ay, oy, ny;
  GtkWidget      *keep = self->anchor;

  if (!self->reached || !gtk_widget_compute_bounds (self->anchor, self->list, &a) ||
      !gtk_widget_compute_bounds (self->reached, self->list, &o) || !gtk_widget_compute_bounds (row, self->list, &n))
    return;
  ay = a.origin.y;
  oy = o.origin.y;
  ny = n.origin.y;
  /* Only a move towards the anchor gives rows back. */
  if (fabs (ny - ay) >= fabs (oy - ay) && (ny - ay) * (oy - ay) >= 0)
    return;
  for (GtkWidget *c = gtk_widget_get_first_child (self->list); c; c = gtk_widget_get_next_sibling (c)) {
    graphene_rect_t b;
    double          y;

    if (!row_ok (self, c) || !gtk_widget_compute_bounds (c, self->list, &b))
      continue;
    y = b.origin.y;
    if (fabs (y - ay) > fabs (oy - ay) || (y - ay) * (oy - ay) < 0)
      continue;
    if (fabs (y - ay) > fabs (ny - ay) || (y - ay) * (ny - ay) < 0) {
      if (row_selected (c) == self->anchor_state)
        toggle_row (self, c);
    }
  }
  /* The list view's own anchor moved with each toggle and its range select counts from it: put it
   * back on the gesture's anchor with two toggles that leave the row as it was. */
  if (self->is_view) {
    view_action (self, keep, FALSE);
    view_action (self, keep, FALSE);
  }
  set_anchor (self, keep);
}

/* The touch has reached ROW: everything between the anchor and it takes the anchor's state. */
static void
extend_to (PrielSelectionGesture *self,
           GtkWidget             *row,
           gint64                 time_ms)
{
  guint before;

  if (!row || row == self->reached || !self->anchor)
    return;
  before = count_selected (self);
  g_object_freeze_notify (G_OBJECT (self));
  retreat (self, row);
  set_reached (self, row);
  range_to (self, row);
  update_count (self);
  g_object_thaw_notify (G_OBJECT (self));
  if (count_selected (self) != before) {
    self->changed = TRUE;
    selection_haptic (self, time_ms);
  }
}

static gboolean
in_strip (PrielSelectionGesture *self)
{
  double h;

  if (!self->scroller)
    return FALSE;
  h = gtk_widget_get_height (self->scroller);
  return self->finger_sy < EDGE_STRIP || self->finger_sy > h - EDGE_STRIP;
}

static void
do_frame (PrielSelectionGesture *self,
          gint64                 time_ms)
{
  GtkAdjustment   *adj;
  double           h, d, step = 0, old, lx, ly;
  graphene_point_t out;

  self->last_step = 0;
  if (!self->owned || !self->scroller || !self->moved_past || !in_strip (self)) {
    if (self->tick_id) {
      gtk_widget_remove_tick_callback (self->list, self->tick_id);
      self->tick_id = 0;
    }
    return;
  }

  adj = scroller_adjustment (self);
  h = gtk_widget_get_height (self->scroller);
  if (self->finger_sy < EDGE_STRIP) {
    d = MAX (self->finger_sy, 0);
    step = -(EDGE_STRIP - d) / EDGE_DIVISOR;
  } else {
    d = MAX (h - self->finger_sy, 0);
    step = (EDGE_STRIP - d) / EDGE_DIVISOR;
  }
  old = gtk_adjustment_get_value (adj);
  gtk_adjustment_set_value (adj, old + step);
  self->last_step = gtk_adjustment_get_value (adj) - old;

  /* The finger has not moved, the list has: the rows that came under it join the range. */
  if (gtk_widget_compute_point (self->scroller, self->list, &GRAPHENE_POINT_INIT (self->finger_sx, self->finger_sy), &out)) {
    lx = out.x;
    ly = out.y;
    (void) lx;
    extend_to (self, target_row (self, self->press_x, ly), time_ms);
  }

  if (self->last_step == 0 && self->tick_id) {
    gtk_widget_remove_tick_callback (self->list, self->tick_id);
    self->tick_id = 0;
  }
}

static gboolean
tick_cb (GtkWidget *widget G_GNUC_UNUSED,
         GdkFrameClock    *clock,
         gpointer          data)
{
  PrielSelectionGesture *self = data;

  do_frame (self, gdk_frame_clock_get_frame_time (clock) / 1000);
  return self->tick_id ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

static void
move_to (PrielSelectionGesture *self,
         double                 y,
         gint64                 time_ms)
{
  int th = 0;

  if (!self->owned || !self->list)
    return;

  if (to_scroller (self, self->press_x, y, &self->finger_sx, &self->finger_sy)) {
    g_object_get (gtk_widget_get_settings (self->list), "gtk-dnd-drag-threshold", &th, NULL);
    if (hypot (self->finger_sx - self->press_sx, self->finger_sy - self->press_sy) > th)
      self->moved_past = TRUE;
  }
  extend_to (self, target_row (self, self->press_x, y), time_ms);

  if (self->moved_past && in_strip (self) && !self->tick_id)
    self->tick_id = gtk_widget_add_tick_callback (self->list, tick_cb, self, NULL);
}

static void
fire (PrielSelectionGesture *self,
      GtkWidget             *row,
      double                 x,
      double                 y,
      gint64                 time_ms)
{
  g_object_freeze_notify (G_OBJECT (self));
  self->owned = TRUE;
  self->changed = FALSE;
  self->moved_past = FALSE;
  self->press_x = x;
  self->scroller = find_scroller (self);
  if (to_scroller (self, x, y, &self->press_sx, &self->press_sy)) {
    self->finger_sx = self->press_sx;
    self->finger_sy = self->press_sy;
  }

  if (!self->active) {
    enter_mode (self);
    set_row (self, row, TRUE);
  } else {
    toggle_row (self, row);
  }
  self->anchor_state = row_selected (row);
  set_reached (self, row);
  update_count (self);
  g_object_thaw_notify (G_OBJECT (self));

  focus_row (row);
  self->last_haptic_ms = time_ms;
  fire_haptic (self, EBB_HAPTIC_LONG_PRESS);
}

static gboolean
has_context_bin (GtkWidget *w)
{
  if (PRIEL_IS_CONTEXT_BIN (w) && priel_context_bin_get_menu_model (PRIEL_CONTEXT_BIN (w)))
    return TRUE;
  for (GtkWidget *c = gtk_widget_get_first_child (w); c; c = gtk_widget_get_next_sibling (c))
    if (has_context_bin (c))
      return TRUE;
  return FALSE;
}

/* A row that holds a PrielContextBin with a menu: the bin's long press wins (P50, C16). The press
 * may land on the row's own padding, so the whole row is searched. */
static gboolean
in_context_bin (GtkWidget *row)
{
  return has_context_bin (row);
}

static void
long_press_pressed_cb (GtkGestureLongPress   *gesture,
                       double                 x,
                       double                 y,
                       PrielSelectionGesture *self)
{
  GtkWidget *row;

  if (!can_select (self) || self->owned)
    return;
  row = row_at (self, x, y);
  if (!row || in_context_bin (row))
    return;

  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  self->owned_seq = gtk_gesture_get_last_updated_sequence (GTK_GESTURE (gesture));
  fire (self, row, x, y, now_ms ());
}

static void
drag_update_cb (GtkGestureDrag        *gesture,
                double offset_x        G_GNUC_UNUSED,
                double offset_y        G_GNUC_UNUSED,
                PrielSelectionGesture *self)
{
  double x, y;

  if (!self->owned)
    return;
  if (gtk_gesture_get_point (GTK_GESTURE (gesture), self->owned_seq, &x, &y))
    move_to (self, y, now_ms ());
}

static void
touch_end_cb (PrielSelectionGesture *self)
{
  end_touch (self);
}

static gboolean
legacy_cb (GtkEventControllerLegacy *c G_GNUC_UNUSED,
           GdkEvent                   *event,
           PrielSelectionGesture      *self)
{
  GdkEventType type;

  if (!self->owned)
    return GDK_EVENT_PROPAGATE;
  type = gdk_event_get_event_type (event);
  /* A second finger changes nothing while the drag lasts. */
  if ((type == GDK_TOUCH_BEGIN || type == GDK_TOUCH_UPDATE || type == GDK_TOUCH_END || type == GDK_TOUCH_CANCEL) &&
      self->owned_seq && gdk_event_get_event_sequence (event) != self->owned_seq)
    return GDK_EVENT_STOP;
  return GDK_EVENT_PROPAGATE;
}

/* ---- the click ---- */

static void
set_click_row (PrielSelectionGesture *self,
               GtkWidget             *row)
{
  if (self->click_row)
    g_object_remove_weak_pointer (G_OBJECT (self->click_row), (gpointer *) &self->click_row);
  self->click_row = row;
  if (row)
    g_object_add_weak_pointer (G_OBJECT (row), (gpointer *) &self->click_row);
}

static void
click_pressed_cb (GtkGestureClick       *gesture,
                  int n_press            G_GNUC_UNUSED,
                  double                 x,
                  double                 y,
                  PrielSelectionGesture *self)
{
  GdkModifierType state = gtk_event_controller_get_current_event_state (GTK_EVENT_CONTROLLER (gesture));

  /* A press that became a scroll had no release. */
  set_click_row (self, NULL);
  if (self->owned || !can_select (self))
    return;
  self->click_ctrl = state & GDK_CONTROL_MASK;
  self->click_shift = state & GDK_SHIFT_MASK;
  set_click_row (self, row_at (self, x, y));
}

static void
click_released_cb (GtkGestureClick       *gesture,
                   int n_press            G_GNUC_UNUSED,
                   double x               G_GNUC_UNUSED,
                   double y               G_GNUC_UNUSED,
                   PrielSelectionGesture *self)
{
  GtkWidget *row = self->click_row;

  if (!row)
    return;
  set_click_row (self, NULL);

  if (self->owned || (!self->active && !self->click_ctrl && !self->click_shift))
    return;

  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  g_object_freeze_notify (G_OBJECT (self));
  if (!self->active) {
    enter_mode (self);
    set_row (self, row, TRUE);
  } else if (self->click_shift && !self->click_ctrl && self->anchor) {
    self->anchor_state = row_selected (self->anchor);
    set_reached (self, NULL);
    extend_to (self, row, now_ms ());
    self->changed = FALSE;
  } else {
    toggle_row (self, row);
  }
  update_count (self);
  g_object_thaw_notify (G_OBJECT (self));
  focus_row (row);
}

/* ---- the keys ---- */

static GtkWidget *
focused_row (PrielSelectionGesture *self)
{
  GtkRoot   *root = gtk_widget_get_root (self->list);
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;

  if (!focus || focus == self->list)
    return NULL;
  focus = direct_child (self, focus);
  return focus && gtk_widget_get_parent (focus) == self->list && row_ok (self, focus) ? focus : NULL;
}

/* Outside the mode the controls inside a row work (docs/design/selection-mode.md, "Meeting the
 * others"): a text field keeps every key, any other control its Space. */
static gboolean
text_has_focus (PrielSelectionGesture *self)
{
  GtkRoot   *root = gtk_widget_get_root (self->list);
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;

  return focus && (GTK_IS_EDITABLE (focus) || GTK_IS_TEXT_VIEW (focus)) && gtk_widget_is_ancestor (focus, self->list);
}

static gboolean
is_leave_key (guint keyval)
{
  return keyval == GDK_KEY_Escape || keyval == GDK_KEY_Back;
}

static gboolean
is_toggle_key (guint keyval)
{
  return keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter;
}

static gboolean
is_space (guint keyval)
{
  return keyval == GDK_KEY_space || keyval == GDK_KEY_KP_Space;
}

static gboolean
is_move_key (guint keyval)
{
  switch (keyval) {
  case GDK_KEY_Up:
  case GDK_KEY_Down:
  case GDK_KEY_Home:
  case GDK_KEY_End:
  case GDK_KEY_Page_Up:
  case GDK_KEY_Page_Down:
  case GDK_KEY_KP_Up:
  case GDK_KEY_KP_Down:
  case GDK_KEY_KP_Home:
  case GDK_KEY_KP_End:
  case GDK_KEY_KP_Page_Up:
  case GDK_KEY_KP_Page_Down:
    return TRUE;
  default:
    return FALSE;
  }
}

static gboolean extend_to_focus_idle (gpointer data);

static gboolean
key_pressed_cb (GtkEventControllerKey *controller G_GNUC_UNUSED,
                guint                             keyval,
                guint keycode                     G_GNUC_UNUSED,
                GdkModifierType                   state,
                PrielSelectionGesture            *self)
{
  GdkModifierType mods = state & gtk_accelerator_get_default_mod_mask ();
  gboolean        ctrl = mods & GDK_CONTROL_MASK, shift = mods & GDK_SHIFT_MASK, alt = mods & GDK_ALT_MASK;
  GtkWidget      *row;
  guint           lower = gdk_keyval_to_lower (keyval);

  if (!self->list || !can_select (self) || (!self->active && text_has_focus (self)))
    return GDK_EVENT_PROPAGATE;

  if (is_leave_key (keyval) && !mods && self->active) {
    leave_mode (self);
    return GDK_EVENT_STOP;
  }

  if (ctrl && !alt) {
    if ((lower == GDK_KEY_a && !shift) || (keyval == GDK_KEY_slash && !shift)) {
      select_all (self);
      return GDK_EVENT_STOP;
    }
    if ((lower == GDK_KEY_a && shift) || keyval == GDK_KEY_backslash) {
      if (!self->active)
        return GDK_EVENT_PROPAGATE;
      unselect_all (self);
      return GDK_EVENT_STOP;
    }
  }

  row = focused_row (self);
  if (!row || alt)
    return GDK_EVENT_PROPAGATE;

  if (is_space (keyval) || is_toggle_key (keyval)) {
    gboolean space = is_space (keyval);

    if (self->active && (!ctrl || space)) {
      g_object_freeze_notify (G_OBJECT (self));
      toggle_row (self, row);
      update_count (self);
      g_object_thaw_notify (G_OBJECT (self));
      return GDK_EVENT_STOP;
    }
    if (!self->active && space && (ctrl || (self->is_view && gtk_widget_is_focus (row)))) {
      g_object_freeze_notify (G_OBJECT (self));
      enter_mode (self);
      set_row (self, row, TRUE);
      update_count (self);
      g_object_thaw_notify (G_OBJECT (self));
      return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
  }

  if (shift && !ctrl && is_move_key (keyval)) {
    if (!self->active || !self->anchor) {
      /* The focused row is the anchor, and the focus moves on from it. */
      g_object_freeze_notify (G_OBJECT (self));
      enter_mode (self);
      set_row (self, row, TRUE);
      update_count (self);
      g_object_thaw_notify (G_OBJECT (self));
    }
    self->anchor_state = row_selected (self->anchor);
    /* Neither list extends by itself: list.select-item stays off, and move_cursor_cb () keeps a
     * list box from selecting. The focus has moved by the time the idle runs, and the range goes
     * from the anchor to it. */
    g_idle_add_full (G_PRIORITY_HIGH_IDLE, extend_to_focus_idle, g_object_ref (self), NULL);
  }
  return GDK_EVENT_PROPAGATE;
}

/* A list box replaces the selection by the row a movement key goes to. With MODIFY only the focus
 * moves, as in a list view. */
static void
move_cursor_cb (GtkListBox            *box,
                GtkMovementStep        step,
                int                    count,
                gboolean               extend,
                gboolean               modify,
                PrielSelectionGesture *self)
{
  if (!self->active || modify)
    return;
  g_signal_stop_emission_by_name (box, "move-cursor");
  g_signal_emit_by_name (box, "move-cursor", step, count, extend, TRUE);
}

static gboolean
extend_to_focus_idle (gpointer data)
{
  PrielSelectionGesture *self = data;
  GtkWidget             *row = self->list ? focused_row (self) : NULL;

  if (row && self->active && self->anchor && !self->owned) {
    g_object_freeze_notify (G_OBJECT (self));
    extend_to (self, row, now_ms ());
    update_count (self);
    g_object_thaw_notify (G_OBJECT (self));
  }
  g_object_unref (self);
  return G_SOURCE_REMOVE;
}

static gboolean
capture_key_cb (GtkEventControllerKey *controller G_GNUC_UNUSED,
                guint                             keyval,
                guint keycode                     G_GNUC_UNUSED,
                GdkModifierType                   state,
                PrielSelectionGesture            *self)
{
  if (self->active && is_leave_key (keyval) && !(state & gtk_accelerator_get_default_mod_mask ())) {
    leave_mode (self);
    return GDK_EVENT_STOP;
  }
  return GDK_EVENT_PROPAGATE;
}

/* ---- the list-box focus guard ---- */

static gboolean
guard_idle_cb (gpointer data)
{
  PrielSelectionGesture *self = data;
  GtkWidget             *row = self->guard_row;

  self->guard_id = 0;
  if (row) {
    g_object_remove_weak_pointer (G_OBJECT (row), (gpointer *) &self->guard_row);
    self->guard_row = NULL;
    gtk_list_box_row_set_selectable (GTK_LIST_BOX_ROW (row), TRUE);
    if (self->guard_selected)
      gtk_list_box_select_row (GTK_LIST_BOX (self->list), GTK_LIST_BOX_ROW (row));
  }
  return G_SOURCE_REMOVE;
}

static void
focus_widget_cb (PrielSelectionGesture *self)
{
  GtkRoot   *root;
  GtkWidget *focus, *row;
  gboolean   in;

  if (!self->list)
    return;
  root = gtk_widget_get_root (self->list);
  focus = root ? gtk_root_get_focus (root) : NULL;
  in = focus && gtk_widget_is_ancestor (focus, self->list);
  row = in ? direct_child (self, focus) : NULL;

  if (!self->is_view && self->active && in && !self->focus_was_in && row && GTK_IS_LIST_BOX_ROW (row) && !self->guard_id) {
    self->guard_row = row;
    g_object_add_weak_pointer (G_OBJECT (row), (gpointer *) &self->guard_row);
    self->guard_selected = row_selected (row);
    gtk_list_box_row_set_selectable (GTK_LIST_BOX_ROW (row), FALSE);
    self->guard_id = g_idle_add_full (G_PRIORITY_HIGH, guard_idle_cb, self, NULL);
  }
  self->focus_was_in = in;
}

static void
rewire_root (PrielSelectionGesture *self)
{
  GtkRoot *root = self->list ? gtk_widget_get_root (self->list) : NULL;

  if ((gpointer) root == (gpointer) self->root_obj)
    return;
  if (self->root_obj) {
    g_signal_handler_disconnect (self->root_obj, self->focus_handler);
    g_object_remove_weak_pointer (G_OBJECT (self->root_obj), (gpointer *) &self->root_obj);
    self->root_obj = NULL;
  }
  if (root && !self->is_view) {
    self->root_obj = GTK_WIDGET (root);
    g_object_add_weak_pointer (G_OBJECT (self->root_obj), (gpointer *) &self->root_obj);
    self->focus_handler = g_signal_connect_swapped (root, "notify::focus-widget", G_CALLBACK (focus_widget_cb), self);
  }
}

/* ---- attaching ---- */

/* Lets go of everything that can outlive the list: the app's model, the window and the rows. */
static void
forget (PrielSelectionGesture *self)
{
  rewire_root (self);
  if (self->model) {
    g_signal_handler_disconnect (self->model, self->model_handlers[0]);
    g_signal_handler_disconnect (self->model, self->model_handlers[1]);
    g_object_remove_weak_pointer (G_OBJECT (self->model), (gpointer *) &self->model);
    self->model = NULL;
  }
  set_anchor (self, NULL);
  set_reached (self, NULL);
  set_click_row (self, NULL);
  if (self->guard_row) {
    gtk_list_box_row_set_selectable (GTK_LIST_BOX_ROW (self->guard_row), TRUE);
    g_object_remove_weak_pointer (G_OBJECT (self->guard_row), (gpointer *) &self->guard_row);
    self->guard_row = NULL;
  }
  g_clear_handle_id (&self->guard_id, g_source_remove);
  self->scroller = NULL;
}

static void
list_gone (gpointer       data,
           GObject *where G_GNUC_UNUSED)
{
  PrielSelectionGesture *self = data;

  self->list = NULL;
  g_clear_object (&self->long_press);
  g_clear_object (&self->drag);
  g_clear_object (&self->click);
  g_clear_object (&self->keys);
  g_clear_object (&self->legacy);
  forget (self);
  self->tick_id = 0;
  self->owned = FALSE;
  if (self->active) {
    self->active = FALSE;
    self->n_selected = 0;
    g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ACTIVE]);
    g_object_notify_by_pspec (G_OBJECT (self), props[PROP_N_SELECTED]);
  }
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_LIST]);
}

static void
list_notify_model_cb (PrielSelectionGesture *self)
{
  rewire_model (self);
}

static void
list_notify_root_cb (PrielSelectionGesture *self)
{
  rewire_root (self);
}

static void
add_controller (PrielSelectionGesture *self,
                GtkEventController   **slot,
                GtkEventController    *controller,
                GtkPropagationPhase    phase)
{
  gtk_event_controller_set_propagation_phase (controller, phase);
  gtk_widget_add_controller (self->list, g_object_ref (controller));
  *slot = controller;
}

static void
attach (PrielSelectionGesture *self,
        GtkWidget             *list)
{
  GtkGesture *long_press, *drag, *click;

  self->list = list;
  self->is_view = GTK_IS_LIST_VIEW (list);
  g_object_weak_ref (G_OBJECT (list), list_gone, self);
  g_object_set_data_full (G_OBJECT (list), "priel-selection-gesture", g_object_ref (self), g_object_unref);

  add_controller (self, &self->legacy, gtk_event_controller_legacy_new (), GTK_PHASE_CAPTURE);
  g_signal_connect (self->legacy, "event", G_CALLBACK (legacy_cb), self);

  click = gtk_gesture_click_new ();
  add_controller (self, &self->click, GTK_EVENT_CONTROLLER (click), GTK_PHASE_CAPTURE);
  g_signal_connect (click, "pressed", G_CALLBACK (click_pressed_cb), self);
  g_signal_connect (click, "released", G_CALLBACK (click_released_cb), self);

  add_controller (self, &self->keys, gtk_event_controller_key_new (), GTK_PHASE_CAPTURE);
  g_signal_connect (self->keys, "key-pressed", G_CALLBACK (key_pressed_cb), self);

  long_press = gtk_gesture_long_press_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (long_press), TRUE);
  add_controller (self, &self->long_press, GTK_EVENT_CONTROLLER (long_press), GTK_PHASE_BUBBLE);
  g_signal_connect (long_press, "pressed", G_CALLBACK (long_press_pressed_cb), self);
  g_signal_connect_swapped (long_press, "cancelled", G_CALLBACK (touch_end_cb), self);

  drag = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (drag), TRUE);
  add_controller (self, &self->drag, GTK_EVENT_CONTROLLER (drag), GTK_PHASE_BUBBLE);
  gtk_gesture_group (long_press, drag);
  g_signal_connect (drag, "drag-update", G_CALLBACK (drag_update_cb), self);
  g_signal_connect_swapped (drag, "end", G_CALLBACK (touch_end_cb), self);
  g_signal_connect_swapped (drag, "cancel", G_CALLBACK (touch_end_cb), self);

  if (self->is_view) {
    g_signal_connect_swapped (list, "notify::model", G_CALLBACK (list_notify_model_cb), self);
    gtk_widget_action_set_enabled (list, "list.select-item", FALSE);
    rewire_model (self);
  } else {
    g_signal_connect_swapped (list, "selected-rows-changed", G_CALLBACK (selection_changed), self);
    g_signal_connect_swapped (list, "notify::selection-mode", G_CALLBACK (selection_mode_cb), self);
    g_signal_connect (list, "move-cursor", G_CALLBACK (move_cursor_cb), self);
    if (gtk_list_box_get_selection_mode (GTK_LIST_BOX (list)) == GTK_SELECTION_MULTIPLE)
      apply_active (self, TRUE);
  }
  g_signal_connect_swapped (list, "notify::root", G_CALLBACK (list_notify_root_cb), self);
  rewire_root (self);

  update_count (self);
  priel_selection_check_refresh_in (list);
}

static void
detach (PrielSelectionGesture *self,
        gboolean               alive)
{
  GtkWidget *list = self->list;

  if (!list)
    return;

  if (alive)
    leave_mode (self);
  end_touch (self);

  g_object_weak_unref (G_OBJECT (list), list_gone, self);
  self->list = NULL;

  g_signal_handlers_disconnect_by_data (list, self);
  forget (self);
  if (self->is_view)
    gtk_widget_action_set_enabled (list, "list.select-item", TRUE);

  GtkEventController *all[] = { self->legacy, self->click, self->keys, self->long_press, self->drag };
  for (guint i = 0; i < G_N_ELEMENTS (all); i++) {
    if (all[i])
      gtk_widget_remove_controller (list, all[i]);
    g_clear_object (&all[i]);
  }
  self->legacy = self->click = self->keys = self->long_press = self->drag = NULL;

  /* The checks look their gesture up again, and find none. */
  g_object_set_data (G_OBJECT (list), "priel-selection-gesture", NULL);
  priel_selection_check_refresh_in (list);
}

/* ---- GObject ---- */

static void
set_key_capture (PrielSelectionGesture *self,
                 GtkWidget             *widget)
{
  if (widget == self->key_capture)
    return;
  if (self->key_capture) {
    if (self->capture_keys)
      gtk_widget_remove_controller (self->key_capture, self->capture_keys);
    g_clear_object (&self->capture_keys);
    g_object_remove_weak_pointer (G_OBJECT (self->key_capture), (gpointer *) &self->key_capture);
  }
  self->key_capture = widget;
  if (widget) {
    g_object_add_weak_pointer (G_OBJECT (widget), (gpointer *) &self->key_capture);
    self->capture_keys = gtk_event_controller_key_new ();
    gtk_event_controller_set_propagation_phase (self->capture_keys, GTK_PHASE_BUBBLE);
    g_signal_connect (self->capture_keys, "key-pressed", G_CALLBACK (capture_key_cb), self);
    gtk_widget_add_controller (widget, g_object_ref (self->capture_keys));
  }
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_KEY_CAPTURE_WIDGET]);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielSelectionGesture *self = PRIEL_SELECTION_GESTURE (object);

  switch (prop_id) {
  case PROP_LIST:
    g_value_set_object (value, self->list);
    break;
  case PROP_ACTIVE:
    g_value_set_boolean (value, self->active);
    break;
  case PROP_N_SELECTED:
    g_value_set_uint (value, self->n_selected);
    break;
  case PROP_KEY_CAPTURE_WIDGET:
    g_value_set_object (value, self->key_capture);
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
  PrielSelectionGesture *self = PRIEL_SELECTION_GESTURE (object);

  switch (prop_id) {
  case PROP_LIST:
    priel_selection_gesture_set_list (self, g_value_get_object (value));
    break;
  case PROP_ACTIVE:
    priel_selection_gesture_set_active (self, g_value_get_boolean (value));
    break;
  case PROP_KEY_CAPTURE_WIDGET:
    priel_selection_gesture_set_key_capture_widget (self, g_value_get_object (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
dispose (GObject *object)
{
  PrielSelectionGesture *self = PRIEL_SELECTION_GESTURE (object);

  detach (self, TRUE);
  set_key_capture (self, NULL);
  if (self->idle_id) {
    g_source_remove (self->idle_id);
    self->idle_id = 0;
  }
  g_clear_pointer (&self->haptics, ebb_haptics_free);

  G_OBJECT_CLASS (priel_selection_gesture_parent_class)->dispose (object);
}

static void
priel_selection_gesture_class_init (PrielSelectionGestureClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->get_property = get_property;
  object_class->set_property = set_property;
  object_class->dispose = dispose;

  /**
   * PrielSelectionGesture:list:
   *
   * The `GtkListView` or `GtkListBox` the gesture works on. Any other widget is refused with a
   * warning, and so is a list that already has a gesture.
   */
  props[PROP_LIST] = g_param_spec_object ("list", NULL, NULL, GTK_TYPE_WIDGET,
                                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSelectionGesture:active:
   *
   * Whether the list is in selection mode.
   *
   * `TRUE` enters with the selection as it is. `FALSE` leaves and unselects every row. It stays
   * `FALSE` without a list and on a list that cannot select more than one item.
   */
  props[PROP_ACTIVE] = g_param_spec_boolean ("active", NULL, NULL, FALSE,
                                             G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSelectionGesture:n-selected:
   *
   * The number of selected items of the list. 0 while [property@Priel.SelectionGesture:active]
   * is `FALSE`.
   */
  props[PROP_N_SELECTED] = g_param_spec_uint ("n-selected", NULL, NULL, 0, G_MAXUINT, 0,
                                              G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSelectionGesture:key-capture-widget:
   *
   * A widget of the app's around the list and its bars. While the mode is on, an Escape or a
   * Back key that arrives there unhandled leaves the mode. Named as
   * `GtkSearchBar:key-capture-widget`.
   */
  props[PROP_KEY_CAPTURE_WIDGET] = g_param_spec_object ("key-capture-widget", NULL, NULL, GTK_TYPE_WIDGET,
                                                        G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);
}

static void
priel_selection_gesture_init (PrielSelectionGesture *self G_GNUC_UNUSED)
{
}

/* ---- public ---- */

PrielSelectionGesture *
priel_selection_gesture_new (void)
{
  return g_object_new (PRIEL_TYPE_SELECTION_GESTURE, NULL);
}

/**
 * priel_selection_gesture_get_list:
 * @self: a selection gesture
 *
 * Gets the list the gesture is attached to.
 *
 * Returns: (transfer none) (nullable): the list view or list box
 */
GtkWidget *
priel_selection_gesture_get_list (PrielSelectionGesture *self)
{
  g_return_val_if_fail (PRIEL_IS_SELECTION_GESTURE (self), NULL);
  return self->list;
}

void
priel_selection_gesture_set_list (PrielSelectionGesture *self,
                                  GtkWidget             *list)
{
  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  g_return_if_fail (list == NULL || GTK_IS_WIDGET (list));

  if (list == self->list)
    return;
  if (list) {
    if (!GTK_IS_LIST_VIEW (list) && !GTK_IS_LIST_BOX (list)) {
      g_warning ("PrielSelectionGesture: %s is neither a GtkListView nor a GtkListBox", G_OBJECT_TYPE_NAME (list));
      return;
    }
    if (g_object_get_data (G_OBJECT (list), "priel-selection-gesture")) {
      g_warning ("PrielSelectionGesture: the list already has a gesture");
      return;
    }
  }

  /* The list may hold the last reference. */
  g_object_ref (self);
  g_object_freeze_notify (G_OBJECT (self));
  detach (self, TRUE);
  if (list)
    attach (self, list);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_LIST]);
  g_object_thaw_notify (G_OBJECT (self));
  g_object_unref (self);
}

gboolean
priel_selection_gesture_get_active (PrielSelectionGesture *self)
{
  g_return_val_if_fail (PRIEL_IS_SELECTION_GESTURE (self), FALSE);
  return self->active;
}

void
priel_selection_gesture_set_active (PrielSelectionGesture *self,
                                    gboolean               active)
{
  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));

  active = !!active;
  if (active == self->active || !self->list || !can_select (self))
    return;
  if (active)
    enter_mode (self);
  else
    leave_mode (self);
}

guint
priel_selection_gesture_get_n_selected (PrielSelectionGesture *self)
{
  g_return_val_if_fail (PRIEL_IS_SELECTION_GESTURE (self), 0);
  return self->n_selected;
}

/**
 * priel_selection_gesture_get_key_capture_widget:
 * @self: a selection gesture
 *
 * Gets the widget whose keys the gesture also handles.
 *
 * Returns: (transfer none) (nullable): the widget
 */
GtkWidget *
priel_selection_gesture_get_key_capture_widget (PrielSelectionGesture *self)
{
  g_return_val_if_fail (PRIEL_IS_SELECTION_GESTURE (self), NULL);
  return self->key_capture;
}

void
priel_selection_gesture_set_key_capture_widget (PrielSelectionGesture *self,
                                                GtkWidget             *widget)
{
  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  g_return_if_fail (widget == NULL || GTK_IS_WIDGET (widget));
  set_key_capture (self, widget);
}

/* ---- the seam ---- */

PrielSelectionGesture *
priel_selection_gesture_get_for_list (GtkWidget *list)
{
  return g_object_get_data (G_OBJECT (list), "priel-selection-gesture");
}

void
priel_selection_gesture_press_row (PrielSelectionGesture *self,
                                   GtkWidget             *row,
                                   gint64                 time_ms)
{
  graphene_rect_t b;

  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  if (!self->list || !can_select (self) || !row_ok (self, row) || self->owned ||
      !gtk_widget_compute_bounds (row, self->list, &b))
    return;
  fire (self, row, b.origin.x + b.size.width / 2, b.origin.y + b.size.height / 2, time_ms);
}

void
priel_selection_gesture_move_to_y (PrielSelectionGesture *self,
                                   double                 y,
                                   gint64                 time_ms)
{
  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  move_to (self, y, time_ms);
}

void
priel_selection_gesture_move_to_row (PrielSelectionGesture *self,
                                     GtkWidget             *row,
                                     gint64                 time_ms)
{
  graphene_rect_t b;

  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  if (self->list && gtk_widget_compute_bounds (row, self->list, &b))
    move_to (self, b.origin.y + b.size.height / 2, time_ms);
}

void
priel_selection_gesture_frame (PrielSelectionGesture *self,
                               gint64                 time_ms)
{
  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  do_frame (self, time_ms);
}

void
priel_selection_gesture_lift (PrielSelectionGesture *self)
{
  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  end_touch (self);
}

void
priel_selection_gesture_cancel (PrielSelectionGesture *self)
{
  g_return_if_fail (PRIEL_IS_SELECTION_GESTURE (self));
  end_touch (self);
}

GtkWidget *
priel_selection_gesture_get_anchor (PrielSelectionGesture *self)
{
  return self->anchor;
}

GtkWidget *
priel_selection_gesture_get_reached (PrielSelectionGesture *self)
{
  return self->reached;
}

gboolean
priel_selection_gesture_get_owned (PrielSelectionGesture *self)
{
  return self->owned;
}

gboolean
priel_selection_gesture_get_ticking (PrielSelectionGesture *self)
{
  return self->tick_id != 0;
}

double
priel_selection_gesture_get_last_step (PrielSelectionGesture *self)
{
  return self->last_step;
}

guint
priel_selection_gesture_get_haptic_count (PrielSelectionGesture *self,
                                          EbbHapticEvent         event)
{
  return self->haptic_count[event];
}
