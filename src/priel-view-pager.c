/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-view-pager-private.h"

#include <adwaita.h>
#include <math.h>

#include "ebb-decision.h"
#include "ebb-swipe-tracker.h"
#include "priel-adwaita-preset.h"
#include "priel-announce-private.h"
#include "priel-stylesheet-private.h"
#include "priel-view-switcher-bin-private.h"

#define _(s) g_dgettext ("priel", s)

/**
 * PrielViewPager:
 *
 * A container that turns the pages of an [class@Adw.ViewStack] by a sideways swipe.
 *
 * Put the stack that holds a window's top-level views into a `PrielViewPager`. The stack stays
 * the app's: add pages to it, read and set its visible page and connect to its signals as without
 * a pager. To have a view switcher's selection follow the finger, put the switcher into a
 * [class@Priel.ViewSwitcherBin].
 *
 * Use a pager only for the views of a view switcher: three to five views that stand side by side
 * and that people change between all the time. Pages that are pushed and popped belong in an
 * [class@Adw.NavigationView], a row of pictures or cards in an [class@Adw.Carousel], and
 * documents that people open and close in an [class@Adw.TabView].
 *
 * A swipe is a shortcut for touchscreens and never the only way to reach a page. Always show a
 * view switcher for the stack. The pager adds <kbd>Ctrl</kbd>+<kbd>Page Up</kbd> and
 * <kbd>Ctrl</kbd>+<kbd>Page Down</kbd> and the actions `pager.previous` and `pager.next`, which
 * work whatever [property@Priel.ViewPager:enabled] says.
 *
 * Inside a page, whatever can use a sideways drag itself gets it first: a view that scrolls
 * sideways, and a [class@Priel.SwipeBin] row on a side where it has an action. A row with actions
 * on both sides cannot be paged by a drag on it, only by a drag beside it, by the switcher and by
 * the keys.
 *
 * At its first and last page the pager does not move, so the swipe is free for whatever is above
 * it, such as going back.
 *
 * The stack's visible page changes when a swipe has come to rest, not when the finger lifts. A
 * page is mapped as soon as a swipe towards it begins, and unmapped again if the swipe returns.
 *
 * # CSS nodes
 *
 * ```
 * view-pager
 * ╰── stack
 *     ├── <page>
 *     ╰── <page>
 * ```
 *
 * The first `<page>` is the visible child of the stack, the second the neighbour that is
 * child-visible while a swipe or its settle runs. The pager has no look of its own.
 *
 * # Accessibility
 *
 * `PrielViewPager` uses the `GTK_ACCESSIBLE_ROLE_GROUP` role. A change of page, by a swipe or by
 * one of the two actions, is announced with the title of the new page. The two actions are
 * exported as accessible actions.
 */

typedef enum {
  KIND_BACK, /* back to the page the touch began with */
  KIND_LAND, /* on to a neighbour, M4 and M6 */
} SettleKind;

struct _PrielViewPager
{
  GtkWidget parent_instance;

  AdwViewStack *stack;
  gboolean      enabled;
  gboolean      allow_mouse_drag;

  EbbPreset           preset;
  EbbSwipeTracker    *tracker;
  GtkGesture         *probe_drag;
  GtkEventController *probe_scroll;

  /* The input watch on the root, and when it last saw a pointer or touch event (monotonic µs; 0
   * when the last input was a key or there was none). */
  GtkEventController *input_watch;
  gint64              pointer_at;

  PrielViewPhase phase;
  SettleKind     kind;
  gboolean       claimed;
  gboolean       landing;
  gboolean       restore_transitions;
  gboolean       transitions_were_on;

  /* The page the touch began with, the page that shows beside it (direction 1 is the page after),
   * and the page a settle lands on. Weak: the app may remove any of them. */
  GtkWidget *start;
  GtkWidget *neighbour;
  int        neighbour_dir;
  GtkWidget *target;

  double    progress; /* offset over width, -1 to 1, positive towards the page after */
  double    base;     /* the offset a swipe began from, px: a caught settle's */
  double    origin;
  gboolean  origin_pending;
  EbbDevice device;

  AdwAnimation   *anim;
  PrielViewMotion motion;

  GPtrArray  *bins;
  GPtrArray  *watched;
  GListModel *pages;
};

enum {
  PROP_0,
  PROP_STACK,
  PROP_ENABLED,
  PROP_ALLOW_MOUSE_DRAG,
  N_PROPS,
};

static GParamSpec *props[N_PROPS];

static GtkBuildableIface *parent_buildable_iface;

static void priel_view_pager_buildable_init (GtkBuildableIface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielViewPager, priel_view_pager, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_BUILDABLE, priel_view_pager_buildable_init))

static void spring_to (PrielViewPager *self, double target, double velocity);
static void update_actions (PrielViewPager *self);

/* ---- the pages ---- */

static gboolean
page_counts (AdwViewStackPage *page)
{
  GtkWidget *child = adw_view_stack_page_get_child (page);

  return adw_view_stack_page_get_visible (page) && gtk_widget_get_visible (child);
}

/* The counting page that lies direction steps from FROM, or NULL. */
static GtkWidget *
find_counting (PrielViewPager *self,
               GtkWidget      *from,
               int             direction)
{
  GListModel *model;
  guint       n, at = G_MAXUINT;
  GtkWidget  *found = NULL;

  if (!self->stack || !from)
    return NULL;

  model = G_LIST_MODEL (adw_view_stack_get_pages (self->stack));
  n = g_list_model_get_n_items (model);
  for (guint i = 0; i < n && at == G_MAXUINT; i++) {
    AdwViewStackPage *page = g_list_model_get_item (model, i);

    if (adw_view_stack_page_get_child (page) == from)
      at = i;
    g_object_unref (page);
  }

  for (gint64 i = (gint64) at + direction; at != G_MAXUINT && i >= 0 && i < n && !found; i += direction) {
    AdwViewStackPage *page = g_list_model_get_item (model, i);

    if (page_counts (page))
      found = adw_view_stack_page_get_child (page);
    g_object_unref (page);
  }
  g_object_unref (model);

  return found;
}

int
priel_view_pager_get_page_index (PrielViewPager *self,
                                 GtkWidget      *child)
{
  GListModel *model;
  int         place = -1, counted = 0;

  if (!self->stack || !child)
    return -1;

  model = G_LIST_MODEL (adw_view_stack_get_pages (self->stack));
  for (guint i = 0; i < g_list_model_get_n_items (model) && place < 0; i++) {
    AdwViewStackPage *page = g_list_model_get_item (model, i);

    if (page_counts (page)) {
      if (adw_view_stack_page_get_child (page) == child)
        place = counted;
      counted++;
    }
    g_object_unref (page);
  }
  g_object_unref (model);

  return place;
}

static gboolean
is_counting (PrielViewPager *self,
             GtkWidget      *child)
{
  return child && priel_view_pager_get_page_index (self, child) >= 0;
}

/* ---- geometry ---- */

static int
pager_width (PrielViewPager *self)
{
  return gtk_widget_get_width (GTK_WIDGET (self));
}

static int
offset_px (PrielViewPager *self)
{
  int width = pager_width (self);

  return CLAMP ((int) round (self->progress * width), -width, width);
}

static gboolean
is_rtl (PrielViewPager *self)
{
  return gtk_widget_get_direction (GTK_WIDGET (self)) == GTK_TEXT_DIR_RTL;
}

static void
queue_bins (PrielViewPager *self)
{
  for (guint i = 0; i < self->bins->len; i++)
    priel_view_switcher_bin_slide_update (g_ptr_array_index (self->bins, i));
}

static void
slide_begin (PrielViewPager *self)
{
  for (guint i = 0; i < self->bins->len; i++)
    priel_view_switcher_bin_slide_begin (g_ptr_array_index (self->bins, i));
}

static void
slide_end (PrielViewPager *self)
{
  for (guint i = 0; i < self->bins->len; i++)
    priel_view_switcher_bin_slide_end (g_ptr_array_index (self->bins, i));
}

static void
set_neighbour (PrielViewPager *self,
               GtkWidget      *neighbour,
               int             direction)
{
  if (self->neighbour == neighbour)
    return;

  if (self->neighbour && self->neighbour != gtk_widget_get_parent (self->neighbour)) {
    GtkWidget *visible = self->stack ? adw_view_stack_get_visible_child (self->stack) : NULL;

    if (self->neighbour != visible)
      gtk_widget_set_child_visible (self->neighbour, FALSE);
  }
  g_set_weak_pointer (&self->neighbour, neighbour);
  self->neighbour_dir = neighbour ? direction : 0;
  if (neighbour)
    gtk_widget_set_child_visible (neighbour, TRUE);
}

/* M3: at most two pages map. The side that shows follows the sign of the offset. */
static void
apply_progress (PrielViewPager *self,
                double          progress)
{
  int sign;

  self->progress = CLAMP (progress, -1.0, 1.0);
  sign = self->progress > 0 ? 1 : (self->progress < 0 ? -1 : 0);

  if (sign != 0 && self->neighbour_dir != sign && !(self->phase == PRIEL_VIEW_PHASE_BACK && self->neighbour_dir == 0))
    set_neighbour (self, find_counting (self, self->start, sign), sign);

  gtk_widget_queue_allocate (GTK_WIDGET (self));
  queue_bins (self);
}

static gboolean
has_page (PrielViewPager *self,
          int             direction)
{
  return self->start && find_counting (self, self->start, direction) != NULL;
}

/* The offset of a finger: whole pixels, held at 0 on a side without a counting page. */
static void
hold_offset (PrielViewPager *self,
             double          offset)
{
  int width = pager_width (self);

  offset = round (offset);
  if ((offset > 0 && !has_page (self, 1)) || (offset < 0 && !has_page (self, -1)))
    offset = 0;
  if (width <= 0) {
    apply_progress (self, 0);
    return;
  }
  apply_progress (self, CLAMP (offset / width, -1.0, 1.0));
}

/* ---- the end of a slide ---- */

static void
stop_animation (PrielViewPager *self)
{
  if (self->anim) {
    adw_animation_pause (self->anim);
    g_clear_object (&self->anim);
  }
  self->motion.running = FALSE;
}

/* M8, M10 and M11: at rest on the page the touch began with. */
static void
finish_back (PrielViewPager *self)
{
  set_neighbour (self, NULL, 0);
  g_clear_weak_pointer (&self->target);
  g_clear_weak_pointer (&self->start);
  self->progress = 0;
  self->phase = PRIEL_VIEW_PHASE_REST;
  self->claimed = FALSE;
  gtk_widget_queue_allocate (GTK_WIDGET (self));
  slide_end (self);
  update_actions (self);
}

/* M12: everything stops at once and the stack shows its own change. */
static void
drop (PrielViewPager *self)
{
  if (self->phase == PRIEL_VIEW_PHASE_REST)
    return;
  stop_animation (self);
  finish_back (self);
}

static char *
strip_mnemonic (const char *title)
{
  GString *out = g_string_new (NULL);

  for (const char *p = title; *p; p++) {
    if (*p == '_') {
      if (p[1] == '_')
        g_string_append_c (out, *p++);
      continue;
    }
    g_string_append_c (out, *p);
  }
  return g_string_free (out, FALSE);
}

static void
announce_page (PrielViewPager *self,
               GtkWidget      *child)
{
  AdwViewStackPage *page;
  const char       *title;
  g_autofree char  *message = NULL;

  if (!self->stack || !child)
    return;
  page = adw_view_stack_get_page (self->stack, child);
  if (!page)
    return;

  title = adw_view_stack_page_get_title (page);
  if (title && *title)
    message = adw_view_stack_page_get_use_underline (page) ? strip_mnemonic (title) : g_strdup (title);
  else
    message = g_strdup_printf (_ ("Page %u"), (guint) priel_view_pager_get_page_index (self, child) + 1);

  priel_announce (GTK_ACCESSIBLE (self), message, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
}

static void
transition_running_cb (AdwViewStack     *stack,
                       GParamSpec *pspec G_GNUC_UNUSED,
                       PrielViewPager   *self)
{
  if (adw_view_stack_get_transition_running (stack))
    return;

  g_signal_handlers_disconnect_by_func (stack, transition_running_cb, self);
  adw_view_stack_set_enable_transitions (stack, self->transitions_were_on);
  self->restore_transitions = FALSE;
}

/* M7, in this order and in one handler. */
static void
land (PrielViewPager *self,
      GtkWidget      *target)
{
  AdwViewStack *stack = self->stack;

  if (!stack || !target || gtk_widget_get_parent (target) != GTK_WIDGET (stack)) {
    finish_back (self);
    return;
  }

  self->transitions_were_on = adw_view_stack_get_enable_transitions (stack);
  adw_view_stack_set_enable_transitions (stack, FALSE);
  self->landing = TRUE;
  adw_view_stack_set_visible_child (stack, target);
  self->landing = FALSE;

  if (self->neighbour && self->neighbour != target)
    gtk_widget_set_child_visible (self->neighbour, FALSE);
  g_clear_weak_pointer (&self->neighbour);
  self->neighbour_dir = 0;
  g_clear_weak_pointer (&self->target);
  g_clear_weak_pointer (&self->start);
  self->progress = 0;
  self->phase = PRIEL_VIEW_PHASE_REST;
  self->claimed = FALSE;
  gtk_widget_queue_allocate (GTK_WIDGET (self));

  slide_end (self);
  announce_page (self, target);
  update_actions (self);

  if (adw_view_stack_get_transition_running (stack)) {
    self->restore_transitions = TRUE;
    g_signal_connect (stack, "notify::transition-running", G_CALLBACK (transition_running_cb), self);
  } else {
    adw_view_stack_set_enable_transitions (stack, self->transitions_were_on);
  }
}

static void
settle_done (PrielViewPager *self)
{
  GtkWidget *target = self->target;

  g_clear_object (&self->anim);
  self->motion.running = FALSE;

  if (self->kind == KIND_LAND && target) {
    g_object_ref (target);
    land (self, target);
    g_object_unref (target);
  } else {
    finish_back (self);
  }
}

static void
progress_cb (double   value,
             gpointer user_data)
{
  apply_progress (user_data, value);
}

static void
spring_done_cb (AdwAnimation *animation G_GNUC_UNUSED,
                PrielViewPager         *self)
{
  self->progress = self->motion.value_to;
  apply_progress (self, self->progress);
  settle_done (self);
}

/* velocity in progress per second. The caller has set the phase and the kind. */
static void
spring_to (PrielViewPager *self,
           double          target,
           double          velocity)
{
  double from = self->progress;

  stop_animation (self);
  self->motion = (PrielViewMotion){ .running = TRUE, .value_from = from, .value_to = target, .initial_velocity = velocity, .damping = 1, .mass = 1, .stiffness = 1000, .epsilon = 0.001, .clamp = TRUE };

  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || pager_width (self) == 0 || fabs (from - target) < 1e-6) {
    apply_progress (self, target);
    settle_done (self);
    return;
  }

  self->anim = adw_spring_animation_new (GTK_WIDGET (self), from, target, adw_spring_params_new (1, 1, 1000),
                                         adw_callback_animation_target_new (progress_cb, self, NULL));
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (self->anim), TRUE);
  adw_spring_animation_set_initial_velocity (ADW_SPRING_ANIMATION (self->anim), velocity);
  self->motion.epsilon = adw_spring_animation_get_epsilon (ADW_SPRING_ANIMATION (self->anim));
  g_signal_connect (self->anim, "done", G_CALLBACK (spring_done_cb), self);
  {
    AdwAnimation *anim = g_object_ref (self->anim);

    adw_animation_play (anim);
    g_object_unref (anim);
  }
}

/* M10: back to the page the touch began with. */
static void
cancel_swipe (PrielViewPager *self,
              double          velocity)
{
  if (self->phase == PRIEL_VIEW_PHASE_REST)
    return;

  self->claimed = FALSE;
  self->phase = PRIEL_VIEW_PHASE_BACK;
  self->kind = KIND_BACK;
  g_clear_weak_pointer (&self->target);
  spring_to (self, 0, velocity);
}

static void
release (PrielViewPager *self,
         double          velocity,
         EbbDevice       device)
{
  int    width = pager_width (self);
  int    direction;
  double progress_velocity;

  if (self->phase != PRIEL_VIEW_PHASE_DRAG)
    return;
  self->claimed = FALSE;
  if (width <= 0) {
    finish_back (self);
    return;
  }

  direction = ebb_settle_direction (offset_px (self), velocity, width, device, &self->preset);
  if (direction != 0 && !has_page (self, direction))
    direction = 0;

  if (device == EBB_DEVICE_TOUCHPAD)
    progress_velocity = velocity / self->preset.touchpad_base_distance;
  else
    progress_velocity = velocity / width;

  /* What the measurement reads back (demo/priel-probe.c): the velocity this release hands to the
   * spring, in px/s. Plain object data, so nothing about it is exported. */
  {
    double *handed = g_new (double, 1);

    *handed = progress_velocity * width;
    g_object_set_data_full (G_OBJECT (self), "priel-release-velocity", handed, g_free);
  }

  if (direction == 0) {
    self->phase = PRIEL_VIEW_PHASE_BACK;
    self->kind = KIND_BACK;
    g_clear_weak_pointer (&self->target);
    spring_to (self, 0, progress_velocity);
    return;
  }

  self->kind = KIND_LAND;
  g_set_weak_pointer (&self->target, find_counting (self, self->start, direction));
  self->phase = (self->progress * direction > 0) ? PRIEL_VIEW_PHASE_FORWARD : PRIEL_VIEW_PHASE_THROUGH;
  if (self->progress == 0)
    self->phase = PRIEL_VIEW_PHASE_FORWARD;
  spring_to (self, direction, progress_velocity);
}

/* ---- the swipe ---- */

static void
tracker_begin_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                  int                      device,
                  PrielViewPager          *self)
{
  GtkWidget *visible = self->stack ? adw_view_stack_get_visible_child (self->stack) : NULL;

  self->device = device;
  self->claimed = TRUE;
  self->origin = 0;
  self->origin_pending = device != EBB_DEVICE_TOUCHPAD;
  self->base = 0;

  if (self->phase == PRIEL_VIEW_PHASE_REST) {
    g_set_weak_pointer (&self->start, visible);
  } else {
    /* M9: the swipe goes on from where the spring was. */
    self->base = offset_px (self);
    stop_animation (self);
    g_clear_weak_pointer (&self->target);
  }

  self->phase = PRIEL_VIEW_PHASE_DRAG;
  slide_begin (self);
}

static void
tracker_update_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                   double                   offset,
                   int device               G_GNUC_UNUSED,
                   PrielViewPager          *self)
{
  if (!self->claimed)
    return;

  if (self->origin_pending) {
    self->origin = offset;
    self->origin_pending = FALSE;
  }

  hold_offset (self, self->base - (offset - self->origin));
}

static void
tracker_end_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                double offset            G_GNUC_UNUSED,
                double                   velocity,
                int                      device,
                PrielViewPager          *self)
{
  if (!self->claimed)
    return;
  release (self, -velocity, device);
}

static void
tracker_cancel_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                   int device               G_GNUC_UNUSED,
                   PrielViewPager          *self)
{
  if (self->claimed)
    cancel_swipe (self, 0);
}

/* touch-arbitration.md § 2: a direction is enabled where a counting page lies, seen from the page
 * the pager would return to. NEGATIVE is the page after, POSITIVE the page before. */
static void
compute_directions (PrielViewPager *self,
                    gboolean       *before,
                    gboolean       *after)
{
  GtkWidget *start = self->stack ? adw_view_stack_get_visible_child (self->stack) : NULL;
  gboolean   settling = self->phase != PRIEL_VIEW_PHASE_REST && self->phase != PRIEL_VIEW_PHASE_DRAG;

  *before = *after = FALSE;
  if (!self->enabled || !gtk_widget_get_mapped (GTK_WIDGET (self)) || !self->stack)
    return;

  if (self->phase != PRIEL_VIEW_PHASE_REST && self->start)
    start = self->start;
  if (!start)
    return;

  *after = find_counting (self, start, 1) != NULL;
  *before = find_counting (self, start, -1) != NULL;
  if (settling) {
    /* M9: the direction that leads back to the start page. */
    if (self->progress > 0)
      *before = TRUE;
    if (self->progress < 0)
      *after = TRUE;
  }
}

gboolean
priel_view_pager_get_openable (PrielViewPager *self,
                               int             direction)
{
  gboolean before, after;

  compute_directions (self, &before, &after);
  return direction > 0 ? after : before;
}

void
priel_view_pager_prepare_touch (PrielViewPager *self)
{
  gboolean before, after;

  compute_directions (self, &before, &after);
  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_POSITIVE, before);
  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_NEGATIVE, after);
}

static void
probe_drag_begin_cb (GtkGestureDrag *gesture G_GNUC_UNUSED,
                     double x                G_GNUC_UNUSED,
                     double y                G_GNUC_UNUSED,
                     PrielViewPager         *self)
{
  priel_view_pager_prepare_touch (self);
}

static void
probe_scroll_begin_cb (GtkEventControllerScroll *scroll G_GNUC_UNUSED,
                       PrielViewPager                  *self)
{
  priel_view_pager_prepare_touch (self);
}

/* ---- the stack's own changes ---- */

static void
update_actions (PrielViewPager *self)
{
  GtkWidget *visible = self->stack ? adw_view_stack_get_visible_child (self->stack) : NULL;

  gtk_widget_action_set_enabled (GTK_WIDGET (self), "pager.previous",
                                 visible && find_counting (self, visible, -1) != NULL);
  gtk_widget_action_set_enabled (GTK_WIDGET (self), "pager.next",
                                 visible && find_counting (self, visible, 1) != NULL);
}

/* Any change to the pages: what a swipe in flight does about it (M10, M12). */
static void
pages_changed (PrielViewPager *self)
{
  if (self->phase != PRIEL_VIEW_PHASE_REST) {
    if (!self->start || !is_counting (self, self->start)) {
      drop (self);
    } else if (self->neighbour_dir != 0 && (!self->neighbour || !is_counting (self, self->neighbour))) {
      g_clear_weak_pointer (&self->neighbour);
      self->neighbour_dir = 0;
      cancel_swipe (self, 0);
    } else if (self->kind == KIND_LAND && self->phase != PRIEL_VIEW_PHASE_DRAG &&
               (!self->target || !is_counting (self, self->target))) {
      cancel_swipe (self, 0);
    }
  }
  update_actions (self);
}

static void
page_notify_cb (GObject *object   G_GNUC_UNUSED,
                GParamSpec *pspec G_GNUC_UNUSED,
                PrielViewPager   *self)
{
  pages_changed (self);
}

static void
unwatch (PrielViewPager *self)
{
  for (guint i = 0; i < self->watched->len; i++)
    g_signal_handlers_disconnect_by_func (g_ptr_array_index (self->watched, i), page_notify_cb, self);
  g_ptr_array_set_size (self->watched, 0);
}

static void
watch (PrielViewPager *self)
{
  GListModel *model;

  unwatch (self);
  if (!self->stack)
    return;

  model = G_LIST_MODEL (adw_view_stack_get_pages (self->stack));
  for (guint i = 0; i < g_list_model_get_n_items (model); i++) {
    AdwViewStackPage *page = g_list_model_get_item (model, i);
    GtkWidget        *child = adw_view_stack_page_get_child (page);

    g_signal_connect (page, "notify::visible", G_CALLBACK (page_notify_cb), self);
    g_signal_connect (child, "notify::visible", G_CALLBACK (page_notify_cb), self);
    /* With a reference: a page that leaves the stack is told to unwatch () after it has gone. */
    g_ptr_array_add (self->watched, page);
    g_ptr_array_add (self->watched, g_object_ref (child));
  }
  g_object_unref (model);
}

static void
items_changed_cb (GListModel *model G_GNUC_UNUSED,
                  guint position    G_GNUC_UNUSED,
                  guint removed     G_GNUC_UNUSED,
                  guint added       G_GNUC_UNUSED,
                  PrielViewPager   *self)
{
  watch (self);
  pages_changed (self);
}

/* Touch and pointer input never opens the on-screen keyboard by itself (Android, iOS): the stack
 * hands the focus to the new page with a Tab-forward move, which lands on a text input and raises
 * the keyboard nobody asked for. Clearing the focus rather than picking a widget: the first
 * non-text widget of the page is arbitrary, and a focus ring shown there would be new. A keyboard
 * user keeps GTK's behaviour: this runs only if the last input was not a key. */
static gboolean
input_event_cb (GtkEventControllerLegacy *controller G_GNUC_UNUSED,
                GdkEvent                            *event,
                PrielViewPager                      *self)
{
  GdkDevice *device = gdk_event_get_device (event);

  switch (gdk_event_get_event_type (event)) {
  case GDK_KEY_PRESS:
  case GDK_KEY_RELEASE:
    self->pointer_at = 0;
    break;
  case GDK_BUTTON_PRESS:
  case GDK_BUTTON_RELEASE:
  case GDK_TOUCH_BEGIN:
  case GDK_TOUCH_END:
    /* The device source decides: a key event from a keyboard source is keyboard input. */
    self->pointer_at = (device && gdk_device_get_source (device) == GDK_SOURCE_KEYBOARD) ? 0 : g_get_monotonic_time ();
    break;
  default:
    break;
  }
  return GDK_EVENT_PROPAGATE;
}

static gboolean
pointer_driven (PrielViewPager *self)
{
  if (self->landing)
    return TRUE;
  return self->pointer_at != 0 &&
         g_get_monotonic_time () - self->pointer_at < (gint64) (self->preset.pointer_focus_window_ms * 1000);
}

static void
drop_text_focus (PrielViewPager *self)
{
  GtkWidget *child = adw_view_stack_get_visible_child (self->stack);
  GtkRoot   *root = gtk_widget_get_root (GTK_WIDGET (self));
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;

  if (child && focus && (GTK_IS_EDITABLE (focus) || GTK_IS_TEXT_VIEW (focus)) &&
      gtk_widget_is_ancestor (focus, child))
    gtk_root_set_focus (root, NULL);
}

static void
root (GtkWidget *widget)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);

  GTK_WIDGET_CLASS (priel_view_pager_parent_class)->root (widget);
  self->input_watch = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (self->input_watch, GTK_PHASE_CAPTURE);
  g_signal_connect (self->input_watch, "event", G_CALLBACK (input_event_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (gtk_widget_get_root (widget)), self->input_watch);
}

static void
unroot (GtkWidget *widget)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);

  if (self->input_watch) {
    gtk_widget_remove_controller (GTK_WIDGET (gtk_widget_get_root (widget)), self->input_watch);
    self->input_watch = NULL;
  }
  self->pointer_at = 0;
  GTK_WIDGET_CLASS (priel_view_pager_parent_class)->unroot (widget);
}

static void
visible_child_cb (AdwViewStack *stack G_GNUC_UNUSED,
                  GParamSpec *pspec   G_GNUC_UNUSED,
                  PrielViewPager     *self)
{
  if (pointer_driven (self))
    drop_text_focus (self);
  /* M12: anyone but the pager turned the stack. */
  if (!self->landing && self->phase != PRIEL_VIEW_PHASE_REST &&
      adw_view_stack_get_visible_child (self->stack) != self->start)
    drop (self);
  update_actions (self);
}

/* ---- widget ---- */

static void
measure (GtkWidget     *widget,
         GtkOrientation orientation,
         int            for_size,
         int           *minimum,
         int           *natural,
         int           *minimum_baseline,
         int           *natural_baseline)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);

  *minimum = *natural = 0;
  *minimum_baseline = *natural_baseline = -1;
  if (self->stack && gtk_widget_should_layout (GTK_WIDGET (self->stack)))
    gtk_widget_measure (GTK_WIDGET (self->stack), orientation, for_size, minimum, natural,
                        minimum_baseline, natural_baseline);
}

static void
size_allocate (GtkWidget *widget,
               int        width,
               int        height,
               int        baseline)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);
  int             offset = offset_px (self);
  int             shift = is_rtl (self) ? offset : -offset;

  ebb_swipe_tracker_set_extent (self->tracker, width);
  if (!self->stack || !gtk_widget_should_layout (GTK_WIDGET (self->stack)))
    return;

  gtk_widget_allocate (GTK_WIDGET (self->stack), width, height, baseline,
                       gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (shift, 0)));

  if (self->neighbour && gtk_widget_get_child_visible (self->neighbour)) {
    int x = (is_rtl (self) ? -self->neighbour_dir : self->neighbour_dir) * width;

    gtk_widget_size_allocate (self->neighbour, &(GtkAllocation){ x, 0, width, height }, -1);
  }
}

static void
snapshot (GtkWidget   *widget,
          GtkSnapshot *snapshot)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);

  if (!self->stack)
    return;

  gtk_widget_snapshot_child (widget, GTK_WIDGET (self->stack), snapshot);

  if (self->neighbour && gtk_widget_get_child_visible (self->neighbour) &&
      gtk_widget_get_mapped (self->neighbour)) {
    int offset = offset_px (self);

    gtk_snapshot_save (snapshot);
    gtk_snapshot_translate (snapshot, &GRAPHENE_POINT_INIT (is_rtl (self) ? offset : -offset, 0));
    gtk_widget_snapshot_child (GTK_WIDGET (self->stack), self->neighbour, snapshot);
    gtk_snapshot_restore (snapshot);
  }
}

static void
unmap (GtkWidget *widget)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);

  /* M11: a swipe that was still down has decided nothing and ends where it began. */
  if (self->phase == PRIEL_VIEW_PHASE_DRAG) {
    stop_animation (self);
    finish_back (self);
  } else if (self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING) {
    adw_animation_skip (self->anim);
  }

  GTK_WIDGET_CLASS (priel_view_pager_parent_class)->unmap (widget);
}

static void
realize (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_view_pager_parent_class)->realize (widget);
  priel_stylesheet_add (gtk_widget_get_display (widget), "view-pager");
}

static void
map (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_view_pager_parent_class)->map (widget);
  update_actions (PRIEL_VIEW_PAGER (widget));
}

static void
direction_changed (GtkWidget                *widget,
                   GtkTextDirection previous G_GNUC_UNUSED)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);

  ebb_swipe_tracker_set_reversed (self->tracker, is_rtl (self));
  if (self->phase == PRIEL_VIEW_PHASE_DRAG)
    cancel_swipe (self, 0);
  gtk_widget_queue_allocate (widget);
}

static void
action_cb (GtkWidget          *widget,
           const char         *action_name,
           GVariant *parameter G_GNUC_UNUSED)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (widget);
  GtkWidget      *visible = self->stack ? adw_view_stack_get_visible_child (self->stack) : NULL;
  GtkWidget      *to = find_counting (self, visible, g_str_equal (action_name, "pager.next") ? 1 : -1);

  if (!to)
    return;

  /* M14: the stack changes at once, as stock. */
  adw_view_stack_set_visible_child (self->stack, to);
  announce_page (self, to);
}

static void
set_stack_internal (PrielViewPager *self,
                    AdwViewStack   *stack)
{
  if (self->stack == stack)
    return;

  drop (self);
  unwatch (self);
  if (self->stack) {
    if (self->pages)
      g_signal_handlers_disconnect_by_func (self->pages, items_changed_cb, self);
    g_clear_object (&self->pages);
    g_signal_handlers_disconnect_by_func (self->stack, visible_child_cb, self);
    g_signal_handlers_disconnect_by_func (self->stack, transition_running_cb, self);
    gtk_widget_unparent (GTK_WIDGET (self->stack));
  }
  self->stack = stack;
  if (stack) {
    gtk_widget_set_parent (GTK_WIDGET (stack), GTK_WIDGET (self));
    self->pages = G_LIST_MODEL (adw_view_stack_get_pages (stack));
    g_signal_connect (self->pages, "items-changed", G_CALLBACK (items_changed_cb), self);
    g_signal_connect (stack, "notify::visible-child", G_CALLBACK (visible_child_cb), self);
    watch (self);
  }
  update_actions (self);
}

static void
dispose (GObject *object)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (object);

  stop_animation (self);
  for (guint i = 0; self->bins && i < self->bins->len; i++)
    priel_view_switcher_bin_slide_end (g_ptr_array_index (self->bins, i));
  if (self->bins)
    g_ptr_array_set_size (self->bins, 0);
  set_stack_internal (self, NULL);
  g_clear_weak_pointer (&self->start);
  g_clear_weak_pointer (&self->neighbour);
  g_clear_weak_pointer (&self->target);
  g_clear_object (&self->tracker);

  G_OBJECT_CLASS (priel_view_pager_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (object);

  g_clear_pointer (&self->bins, g_ptr_array_unref);
  g_clear_pointer (&self->watched, g_ptr_array_unref);

  G_OBJECT_CLASS (priel_view_pager_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielViewPager *self = PRIEL_VIEW_PAGER (object);

  switch (prop_id) {
  case PROP_STACK:
    g_value_set_object (value, self->stack);
    break;
  case PROP_ENABLED:
    g_value_set_boolean (value, self->enabled);
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    g_value_set_boolean (value, self->allow_mouse_drag);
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
  PrielViewPager *self = PRIEL_VIEW_PAGER (object);

  switch (prop_id) {
  case PROP_STACK:
    priel_view_pager_set_stack (self, g_value_get_object (value));
    break;
  case PROP_ENABLED:
    priel_view_pager_set_enabled (self, g_value_get_boolean (value));
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    priel_view_pager_set_allow_mouse_drag (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_view_pager_class_init (PrielViewPagerClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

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
  widget_class->direction_changed = direction_changed;
  widget_class->root = root;
  widget_class->unroot = unroot;

  /**
   * PrielViewPager:stack:
   *
   * The stack whose pages the pager turns, and the pager's only child.
   *
   * The app builds and fills it as without a pager.
   */
  props[PROP_STACK] = g_param_spec_object ("stack", NULL, NULL, ADW_TYPE_VIEW_STACK,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielViewPager:enabled:
   *
   * Whether a swipe is claimed.
   *
   * `FALSE` leaves every touch to the page and to whatever is above the pager. The keys, the two
   * actions and the switcher work either way.
   */
  props[PROP_ENABLED] = g_param_spec_boolean ("enabled", NULL, NULL, TRUE,
                                              G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielViewPager:allow-mouse-drag:
   *
   * Whether a drag with the primary mouse button pages.
   *
   * Mirrors `AdwSwipeTracker:allow-mouse-drag`. `FALSE` leaves a mouse to the page. A touchscreen
   * and a touchpad work either way. A change applies from the next press.
   */
  props[PROP_ALLOW_MOUSE_DRAG] = g_param_spec_boolean ("allow-mouse-drag", NULL, NULL, FALSE,
                                                       G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  gtk_widget_class_install_action (widget_class, "pager.previous", NULL, action_cb);
  gtk_widget_class_install_action (widget_class, "pager.next", NULL, action_cb);
  gtk_widget_class_add_binding_action (widget_class, GDK_KEY_Page_Up, GDK_CONTROL_MASK, "pager.previous", NULL);
  gtk_widget_class_add_binding_action (widget_class, GDK_KEY_Page_Down, GDK_CONTROL_MASK, "pager.next", NULL);

  gtk_widget_class_set_css_name (widget_class, "view-pager");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GROUP);
}

static void
priel_view_pager_init (PrielViewPager *self)
{
  self->enabled = TRUE;
  self->bins = g_ptr_array_new ();
  self->watched = g_ptr_array_new_with_free_func (g_object_unref);
  priel_adwaita_preset (FALSE, &self->preset);

  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);

  /* A touch and a primary-button drag both need the answer before the tracker claims. Both probes first, so that they answer before the tracker's own gestures can claim. */
  self->probe_drag = gtk_gesture_drag_new ();
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->probe_drag), GTK_PHASE_CAPTURE);
  g_signal_connect (self->probe_drag, "drag-begin", G_CALLBACK (probe_drag_begin_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->probe_drag));

  self->probe_scroll = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  gtk_event_controller_set_propagation_phase (self->probe_scroll, GTK_PHASE_CAPTURE);
  g_signal_connect (self->probe_scroll, "scroll-begin", G_CALLBACK (probe_scroll_begin_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->probe_scroll);

  self->tracker = ebb_swipe_tracker_new (GTK_WIDGET (self), GTK_ORIENTATION_HORIZONTAL, &self->preset);
  ebb_swipe_tracker_set_mouse_enabled (self->tracker, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_POSITIVE, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_NEGATIVE, FALSE);
  ebb_swipe_tracker_set_reversed (self->tracker, is_rtl (self));
  g_signal_connect (self->tracker, "begin", G_CALLBACK (tracker_begin_cb), self);
  g_signal_connect (self->tracker, "update", G_CALLBACK (tracker_update_cb), self);
  g_signal_connect (self->tracker, "end", G_CALLBACK (tracker_end_cb), self);
  g_signal_connect (self->tracker, "cancel", G_CALLBACK (tracker_cancel_cb), self);

  update_actions (self);
}

static void
add_child (GtkBuildable *buildable,
           GtkBuilder   *builder,
           GObject      *child,
           const char   *type)
{
  if (ADW_IS_VIEW_STACK (child) && !type)
    priel_view_pager_set_stack (PRIEL_VIEW_PAGER (buildable), ADW_VIEW_STACK (child));
  else
    parent_buildable_iface->add_child (buildable, builder, child, type);
}

static void
priel_view_pager_buildable_init (GtkBuildableIface *iface)
{
  parent_buildable_iface = g_type_interface_peek_parent (iface);
  iface->add_child = add_child;
}

/* ---- public API ---- */

/**
 * priel_view_pager_new:
 *
 * Creates a new `PrielViewPager`.
 *
 * Returns: (transfer floating): the new pager
 */
GtkWidget *
priel_view_pager_new (void)
{
  return g_object_new (PRIEL_TYPE_VIEW_PAGER, NULL);
}

/**
 * priel_view_pager_get_stack:
 * @self: a pager
 *
 * Gets the stack the pager turns.
 *
 * Returns: (transfer none) (nullable): the stack
 */
AdwViewStack *
priel_view_pager_get_stack (PrielViewPager *self)
{
  g_return_val_if_fail (PRIEL_IS_VIEW_PAGER (self), NULL);

  return self->stack;
}

/**
 * priel_view_pager_set_stack:
 * @self: a pager
 * @stack: (nullable): the stack to turn
 *
 * Sets the stack the pager turns.
 */
void
priel_view_pager_set_stack (PrielViewPager *self,
                            AdwViewStack   *stack)
{
  g_return_if_fail (PRIEL_IS_VIEW_PAGER (self));
  g_return_if_fail (stack == NULL || ADW_IS_VIEW_STACK (stack));

  if (self->stack == stack)
    return;
  if (stack && gtk_widget_get_parent (GTK_WIDGET (stack))) {
    gtk_widget_set_parent (GTK_WIDGET (stack), GTK_WIDGET (self));
    return;
  }

  set_stack_internal (self, stack);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_STACK]);
}

/**
 * priel_view_pager_get_enabled:
 * @self: a pager
 *
 * Gets whether a swipe is claimed.
 *
 * Returns: whether the pager claims swipes
 */
gboolean
priel_view_pager_get_enabled (PrielViewPager *self)
{
  g_return_val_if_fail (PRIEL_IS_VIEW_PAGER (self), FALSE);

  return self->enabled;
}

/**
 * priel_view_pager_set_enabled:
 * @self: a pager
 * @enabled: whether a swipe is claimed
 *
 * Sets whether a swipe is claimed.
 */
void
priel_view_pager_set_enabled (PrielViewPager *self,
                              gboolean        enabled)
{
  g_return_if_fail (PRIEL_IS_VIEW_PAGER (self));

  enabled = !!enabled;
  if (self->enabled == enabled)
    return;

  self->enabled = enabled;
  /* M10 during a claimed swipe, nothing during a settle. */
  if (!enabled && self->phase == PRIEL_VIEW_PHASE_DRAG)
    cancel_swipe (self, 0);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ENABLED]);
}

/**
 * priel_view_pager_get_allow_mouse_drag:
 * @self: a pager
 *
 * Gets whether a drag with the primary mouse button pages.
 *
 * Returns: whether a mouse drag pages
 */
gboolean
priel_view_pager_get_allow_mouse_drag (PrielViewPager *self)
{
  g_return_val_if_fail (PRIEL_IS_VIEW_PAGER (self), FALSE);

  return self->allow_mouse_drag;
}

/**
 * priel_view_pager_set_allow_mouse_drag:
 * @self: a pager
 * @allow_mouse_drag: whether a mouse drag pages
 *
 * Sets whether a drag with the primary mouse button pages.
 */
void
priel_view_pager_set_allow_mouse_drag (PrielViewPager *self,
                                       gboolean        allow_mouse_drag)
{
  g_return_if_fail (PRIEL_IS_VIEW_PAGER (self));

  allow_mouse_drag = !!allow_mouse_drag;
  if (self->allow_mouse_drag == allow_mouse_drag)
    return;

  self->allow_mouse_drag = allow_mouse_drag;
  ebb_swipe_tracker_set_mouse_enabled (self->tracker, allow_mouse_drag);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ALLOW_MOUSE_DRAG]);
}

/* ---- the bins and the seam ---- */

void
priel_view_pager_add_bin (PrielViewPager       *self,
                          PrielViewSwitcherBin *bin)
{
  if (!self->bins || g_ptr_array_find (self->bins, bin, NULL))
    return;
  g_ptr_array_add (self->bins, bin);
  if (self->phase != PRIEL_VIEW_PHASE_REST)
    priel_view_switcher_bin_slide_begin (bin);
}

void
priel_view_pager_remove_bin (PrielViewPager       *self,
                             PrielViewSwitcherBin *bin)
{
  if (self->bins)
    g_ptr_array_remove (self->bins, bin);
}

gboolean
priel_view_pager_get_slide (PrielViewPager *self,
                            GtkWidget     **start,
                            GtkWidget     **neighbour,
                            double         *fraction)
{
  if (start)
    *start = self->start;
  if (neighbour)
    *neighbour = self->neighbour;
  if (fraction)
    *fraction = fabs ((double) offset_px (self) / MAX (pager_width (self), 1));

  return self->phase != PRIEL_VIEW_PHASE_REST && self->start != NULL;
}

void
priel_view_pager_hold (PrielViewPager *self,
                       int             offset)
{
  GtkWidget *visible = self->stack ? adw_view_stack_get_visible_child (self->stack) : NULL;

  if (self->phase == PRIEL_VIEW_PHASE_REST) {
    if (!visible)
      return;
    g_set_weak_pointer (&self->start, visible);
    self->phase = PRIEL_VIEW_PHASE_DRAG;
    slide_begin (self);
  } else {
    stop_animation (self);
    self->phase = PRIEL_VIEW_PHASE_DRAG;
  }
  hold_offset (self, offset);
}

void
priel_view_pager_release (PrielViewPager *self,
                          double          velocity,
                          EbbDevice       device)
{
  release (self, velocity, device);
}

void
priel_view_pager_cancel (PrielViewPager *self)
{
  cancel_swipe (self, 0);
}

PrielViewPhase
priel_view_pager_get_phase (PrielViewPager *self)
{
  return self->phase;
}

int
priel_view_pager_get_offset (PrielViewPager *self)
{
  return offset_px (self);
}

double
priel_view_pager_get_fraction (PrielViewPager *self)
{
  return fabs (self->progress);
}

GtkWidget *
priel_view_pager_get_start_page (PrielViewPager *self)
{
  return self->start;
}

GtkWidget *
priel_view_pager_get_neighbour (PrielViewPager *self)
{
  return self->neighbour;
}

void
priel_view_pager_get_motion (PrielViewPager  *self,
                             PrielViewMotion *motion)
{
  *motion = self->motion;
  motion->running = self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING;
}

EbbSwipeTracker *
priel_view_pager_get_tracker (PrielViewPager *self)
{
  return self->tracker;
}
