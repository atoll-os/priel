/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-swipe-bin-private.h"

#include <adwaita.h>
#include <math.h>

#include "ebb-decision.h"
#include "ebb-haptics.h"
#include "ebb-swipe-tracker.h"
#include "priel-adwaita-preset.h"
#include "priel-announce-private.h"
#include "priel-stylesheet-private.h"

/**
 * PrielSwipeBin:
 *
 * A row's content that slides aside to show an action.
 *
 * Use `PrielSwipeBin` as the child of a list row, to give a touchscreen the shortcut that mail
 * apps made familiar: move the row towards the end to reveal the start action, towards the start
 * to reveal the end action, and let go past the arm distance or with a flick to run it.
 *
 * The swipe is a shortcut and never the only way. `PrielSwipeBin` offers every action as an item
 * of [property@Priel.SwipeBin:menu-model], for the context menu of the row, and as the widget
 * actions `swipe.start` and `swipe.end`. Bind the same `GAction` to a shortcut as well.
 *
 * A side opens only while its [class@Priel.SwipeAction] is set, enabled and has an action name.
 * The bin looks the action up from itself, so `app.`, `win.` and any group on the row are found,
 * and activates it after the row has settled. It has no signal.
 *
 * An action that removes the item should set [property@Priel.SwipeAction:dismisses]. The row then
 * closes before the action runs, and the app shows its Undo toast in the handler.
 *
 * A quick flick commits after a few pixels. An action that cannot be undone, such as a call, should
 * set [property@Priel.SwipeAction:requires-distance].
 *
 * On a page that a back swipe would pop, a touch that starts within 32 px of the leading edge of
 * the [class@Adw.NavigationView] goes back and does not open the start side.
 *
 * In a list view, tell the action its item through [property@Priel.SwipeAction:action-target] and
 * set it when the factory binds the row. The bin keeps the target of a committed swipe, so the
 * action reaches the item that was swiped even when the list reuses the row before it has settled.
 * An action that asks the row for its item instead can find another one there.
 *
 * # CSS nodes
 *
 * ```
 * swipe-bin[.armed]
 * ├── widget.action[.destructive|.success|.warning]
 * │   └── image
 * └── widget.content
 *     └── <child>
 * ```
 *
 * The `action` node exists only while the bin is not at rest.
 *
 * # Accessibility
 *
 * `PrielSwipeBin` uses the `GTK_ACCESSIBLE_ROLE_GROUP` role. The image of the strip is
 * presentational. Both actions are exported as accessible actions, and a committed swipe
 * announces the title of its action.
 */

/* ---- the two private boxes: the strip and the sliding content ---- */

#define PRIEL_TYPE_SWIPE_PANE (priel_swipe_pane_get_type ())
G_DECLARE_FINAL_TYPE (PrielSwipePane, priel_swipe_pane, PRIEL, SWIPE_PANE, GtkWidget)

struct _PrielSwipePane
{
  GtkWidget parent_instance;

  GtkWidget *child;
  gboolean   strip; /* no minimum width, the child sits at its natural size against one edge */
  gboolean   right;
};

G_DEFINE_FINAL_TYPE (PrielSwipePane, priel_swipe_pane, GTK_TYPE_WIDGET)

static void
pane_measure (GtkWidget     *widget,
              GtkOrientation orientation,
              int            for_size,
              int           *minimum,
              int           *natural,
              int           *minimum_baseline,
              int           *natural_baseline)
{
  PrielSwipePane *self = PRIEL_SWIPE_PANE (widget);

  *minimum = *natural = 0;
  *minimum_baseline = *natural_baseline = -1;

  if (self->strip && orientation == GTK_ORIENTATION_HORIZONTAL)
    return;
  if (self->child && gtk_widget_should_layout (self->child))
    gtk_widget_measure (self->child, orientation, self->strip ? -1 : for_size, minimum, natural, NULL, NULL);
}

static void
pane_size_allocate (GtkWidget   *widget,
                    int          width,
                    int          height,
                    int baseline G_GNUC_UNUSED)
{
  PrielSwipePane *self = PRIEL_SWIPE_PANE (widget);

  if (!self->child || !gtk_widget_should_layout (self->child))
    return;

  if (self->strip) {
    int nat_w = 0, nat_h = 0;

    gtk_widget_measure (self->child, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &nat_w, NULL, NULL);
    gtk_widget_measure (self->child, GTK_ORIENTATION_VERTICAL, nat_w, NULL, &nat_h, NULL, NULL);
    gtk_widget_size_allocate (self->child,
                              &(GtkAllocation){ self->right ? width - nat_w : 0, (height - nat_h) / 2, nat_w, nat_h },
                              -1);
  } else {
    gtk_widget_size_allocate (self->child, &(GtkAllocation){ 0, 0, width, height }, -1);
  }
}

static void
pane_dispose (GObject *object)
{
  PrielSwipePane *self = PRIEL_SWIPE_PANE (object);

  g_clear_pointer (&self->child, gtk_widget_unparent);

  G_OBJECT_CLASS (priel_swipe_pane_parent_class)->dispose (object);
}

static void
priel_swipe_pane_class_init (PrielSwipePaneClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = pane_dispose;
  widget_class->measure = pane_measure;
  widget_class->size_allocate = pane_size_allocate;

  gtk_widget_class_set_css_name (widget_class, "widget");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GENERIC);
}

static void
priel_swipe_pane_init (PrielSwipePane *self G_GNUC_UNUSED)
{
}

static GtkWidget *
pane_new (const char *css_class,
          gboolean    strip)
{
  PrielSwipePane *self = g_object_new (PRIEL_TYPE_SWIPE_PANE, NULL);

  self->strip = strip;
  gtk_widget_add_css_class (GTK_WIDGET (self), css_class);
  if (strip)
    gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);
  return GTK_WIDGET (self);
}

static void
pane_set_child (GtkWidget *pane,
                GtkWidget *child)
{
  PrielSwipePane *self = PRIEL_SWIPE_PANE (pane);

  if (self->child)
    gtk_widget_unparent (self->child);
  self->child = child;
  if (child)
    gtk_widget_set_parent (child, pane);
}

/* ---- the bin ---- */

typedef enum {
  SIDE_START,
  SIDE_END,
  N_SIDES,
} Side;

/* Which way the finger that is down went. */
typedef enum {
  WAY_OPEN,
  WAY_SIDEWAYS,
  WAY_OTHER,
} Way;

struct _PrielSwipeBin
{
  GtkWidget parent_instance;

  GtkWidget *child;
  GtkWidget *content;
  GtkWidget *strip;
  GtkWidget *strip_image;

  PrielSwipeAction *actions[N_SIDES];
  GMenu            *menu;

  /* What a committed swipe will run, taken at the release: a list may hand the row to another item,
   * and its factory set that item's target, before the row has settled. */
  char     *commit_title;
  char     *commit_name;
  GVariant *commit_target;

  GtkGesture         *probe_drag;
  GtkGesture         *guard;
  Way                 way;
  GtkEventController *probe_scroll;
  EbbSwipeTracker    *tracker;
  EbbPreset           preset;
  EbbHaptics         *haptics;

  AdwAnimation    *anim;
  AdwAnimation    *collapse_anim;
  gboolean         last_collapse;
  int              pending_offset;
  PrielSwipeMotion motion;

  PrielSwipeSide  side;
  PrielSwipePhase phase;
  double          progress; /* offset / width */
  double          collapse;
  double          release_velocity; /* px/s towards the open side, for the probe */

  gboolean  claimed;
  gboolean  origin_pending;
  double    origin;
  int       base;
  int       rendered; /* offset of the last allocation, what the eye last saw */
  EbbDevice device;
  gboolean  armed;
  gboolean  armed_fired;
  gboolean  allow_mouse_drag;

  char                             *announcement;
  GtkAccessibleAnnouncementPriority announcement_priority;
  guint                             announcement_count;
  guint                             haptic_count[EBB_HAPTIC_N_EVENTS];
};

enum {
  PROP_0,
  PROP_CHILD,
  PROP_START_ACTION,
  PROP_END_ACTION,
  PROP_MENU_MODEL,
  PROP_ALLOW_MOUSE_DRAG,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

static GtkBuildableIface *parent_buildable_iface;

static void priel_swipe_bin_buildable_init (GtkBuildableIface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielSwipeBin, priel_swipe_bin, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_BUILDABLE, priel_swipe_bin_buildable_init))

static const char *const swipe_action_names[N_SIDES] = { "swipe.start", "swipe.end" };

static void spring_to (PrielSwipeBin *self, double target, double velocity);

/* ---- helpers ---- */

static Side
side_of (PrielSwipeSide side)
{
  return side == PRIEL_SWIPE_SIDE_END ? SIDE_END : SIDE_START;
}

/* +1 when the open side lies at the start of the offset the tracker reports, -1 at the end. */
static int
side_sign (PrielSwipeBin *self)
{
  return self->side == PRIEL_SWIPE_SIDE_END ? -1 : 1;
}

/* The direction in which the content moves on screen. */
static int
screen_sign (PrielSwipeBin *self)
{
  gboolean ltr = gtk_widget_get_direction (GTK_WIDGET (self)) != GTK_TEXT_DIR_RTL;

  return (side_sign (self) > 0) == ltr ? 1 : -1;
}

static int
bin_width (PrielSwipeBin *self)
{
  return gtk_widget_get_width (GTK_WIDGET (self));
}

static int
offset_px (PrielSwipeBin *self)
{
  int width = bin_width (self);

  return CLAMP ((int) round (self->progress * width), 0, width);
}

static gboolean
reduced_motion (PrielSwipeBin *self)
{
  int value = 0;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-interface-reduced-motion", &value, NULL);
  return value == GTK_REDUCED_MOTION_REDUCE;
}

static void
fire_haptic (PrielSwipeBin *self,
             EbbHapticEvent event)
{
  self->haptic_count[event]++;

  if (!self->haptics) {
    GApplication *app = g_application_get_default ();
    const char   *id = app ? g_application_get_application_id (app) : NULL;

    self->haptics = ebb_haptics_new (id ? id : "eu.jumplink.Priel", priel_adwaita_haptic_names (), NULL);
  }
  ebb_haptics_fire (self->haptics, event);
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
announce (PrielSwipeBin *self,
          const char    *title)
{
  if (!title || !*title)
    return;

  g_free (self->announcement);
  self->announcement = strip_mnemonic (title);
  self->announcement_priority = GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM;
  self->announcement_count++;
  priel_announce (GTK_ACCESSIBLE (self), self->announcement, self->announcement_priority);
}

static gboolean
side_ready (PrielSwipeBin *self,
            Side           side)
{
  PrielSwipeAction *action = self->actions[side];

  return action && priel_swipe_action_get_enabled (action) && priel_swipe_action_get_action_name (action);
}

/* Decision 0001, rule 2: the row claims inside its bounds and the navigation view keeps a strip
 * along the leading edge of ITSELF, because that is where its own swipe begins. The strip is only
 * a question for a touch on a page that can pop; X is in the bin's coordinates, negative for a
 * scroll, which has no position and so never starts in the strip. */
static gboolean
in_back_strip (PrielSwipeBin *self,
               double         x,
               double         y)
{
  GtkWidget       *page = gtk_widget_get_ancestor (GTK_WIDGET (self), ADW_TYPE_NAVIGATION_PAGE);
  GtkWidget       *view;
  graphene_point_t in_view;

  if (x < 0 || !page || !adw_navigation_page_get_can_pop (ADW_NAVIGATION_PAGE (page)))
    return FALSE;

  view = gtk_widget_get_ancestor (page, ADW_TYPE_NAVIGATION_VIEW);
  if (!view || !adw_navigation_view_get_previous_page (ADW_NAVIGATION_VIEW (view), ADW_NAVIGATION_PAGE (page)))
    return FALSE;
  if (!gtk_widget_compute_point (GTK_WIDGET (self), view, &GRAPHENE_POINT_INIT (x, y), &in_view))
    return FALSE;

  if (gtk_widget_get_direction (view) == GTK_TEXT_DIR_RTL)
    return in_view.x > gtk_widget_get_width (view) - self->preset.edge_strip_px;
  return in_view.x < self->preset.edge_strip_px;
}

/* The second strip (docs/design/sidebar-gesture.md): a collapsed AdwOverlaySplitView opens its
 * sidebar from a strip along the sidebar's edge, and under decision 0001's rule 2 navigation keeps
 * that strip. The row leaves the side whose swipe would open the sidebar to a touch that starts
 * inside it. The rectangle comes from the split view, already mirrored for RTL; a scroll has no
 * position and is never inside. */
static gboolean
in_show_strip (PrielSwipeBin *self,
               Side           side,
               double         x,
               double         y)
{
  GtkWidget       *split = gtk_widget_get_ancestor (GTK_WIDGET (self), ADW_TYPE_OVERLAY_SPLIT_VIEW);
  GdkRectangle     area;
  graphene_point_t in_split;
  GtkPackType      position;

  if (x < 0 || !split || !adw_overlay_split_view_get_collapsed (ADW_OVERLAY_SPLIT_VIEW (split)) ||
      !adw_overlay_split_view_get_enable_show_gesture (ADW_OVERLAY_SPLIT_VIEW (split)) ||
      adw_swipeable_get_progress (ADW_SWIPEABLE (split)) > 0)
    return FALSE;

  position = adw_overlay_split_view_get_sidebar_position (ADW_OVERLAY_SPLIT_VIEW (split));
  if ((position == GTK_PACK_START) != (side == SIDE_START))
    return FALSE;

  adw_swipeable_get_swipe_area (ADW_SWIPEABLE (split), ADW_NAVIGATION_DIRECTION_FORWARD, TRUE, &area);
  if (!gtk_widget_compute_point (GTK_WIDGET (self), split, &GRAPHENE_POINT_INIT (x, y), &in_split))
    return FALSE;

  return in_split.x >= area.x && in_split.x < area.x + area.width &&
         in_split.y >= area.y && in_split.y < area.y + area.height;
}

/* ---- strip ---- */

static void
update_strip (PrielSwipeBin *self)
{
  PrielSwipeAction *action;
  const char       *icon;

  if (!self->strip || self->side == PRIEL_SWIPE_SIDE_NONE)
    return;

  action = self->actions[side_of (self->side)];
  if (!action)
    return;

  icon = priel_swipe_action_get_icon_name (action);
  gtk_image_set_from_icon_name (GTK_IMAGE (self->strip_image), icon);
  gtk_widget_set_visible (self->strip_image, icon != NULL);

  gtk_widget_remove_css_class (self->strip, "destructive");
  gtk_widget_remove_css_class (self->strip, "success");
  gtk_widget_remove_css_class (self->strip, "warning");
  switch (priel_swipe_action_get_role (action)) {
  case PRIEL_SWIPE_ROLE_DESTRUCTIVE:
    gtk_widget_add_css_class (self->strip, "destructive");
    break;
  case PRIEL_SWIPE_ROLE_SUCCESS:
    gtk_widget_add_css_class (self->strip, "success");
    break;
  case PRIEL_SWIPE_ROLE_WARNING:
    gtk_widget_add_css_class (self->strip, "warning");
    break;
  case PRIEL_SWIPE_ROLE_ACCENT:
  default:
    break;
  }
}

static void
open_strip (PrielSwipeBin *self)
{
  if (!self->strip) {
    self->strip = pane_new ("action", TRUE);
    self->strip_image = g_object_new (GTK_TYPE_IMAGE, "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION, NULL);
    pane_set_child (self->strip, self->strip_image);
    gtk_widget_insert_before (self->strip, GTK_WIDGET (self), self->content);
  }
  update_strip (self);
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
set_armed (PrielSwipeBin *self,
           gboolean       armed)
{
  if (self->armed == armed)
    return;

  self->armed = armed;
  if (armed)
    gtk_widget_add_css_class (GTK_WIDGET (self), "armed");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (self), "armed");
}

static void
update_swipe_actions (PrielSwipeBin *self)
{
  for (int i = 0; i < N_SIDES; i++)
    gtk_widget_action_set_enabled (GTK_WIDGET (self), swipe_action_names[i], side_ready (self, i));
}

static void
rebuild_menu (PrielSwipeBin *self)
{
  g_menu_remove_all (self->menu);

  for (int i = 0; i < N_SIDES; i++) {
    PrielSwipeAction *action = self->actions[i];
    const char       *title = action ? priel_swipe_action_get_title (action) : NULL;
    const char       *name = action ? priel_swipe_action_get_action_name (action) : NULL;
    GMenuItem        *item;

    if (!title || !name)
      continue;

    item = g_menu_item_new (title, NULL);
    g_menu_item_set_action_and_target_value (item, name, priel_swipe_action_get_action_target_value (action));
    g_menu_append_item (self->menu, item);
    g_object_unref (item);
  }
}

/* ---- going to rest ---- */

static void
stop_animations (PrielSwipeBin *self)
{
  if (self->anim) {
    adw_animation_pause (self->anim);
    g_clear_object (&self->anim);
  }
  if (self->collapse_anim) {
    adw_animation_pause (self->collapse_anim);
    g_clear_object (&self->collapse_anim);
  }
}

static void
rest (PrielSwipeBin *self)
{
  stop_animations (self);
  self->side = PRIEL_SWIPE_SIDE_NONE;
  self->phase = PRIEL_SWIPE_PHASE_REST;
  self->progress = 0;
  self->collapse = 0;
  self->claimed = FALSE;
  self->armed_fired = FALSE;
  set_armed (self, FALSE);
  ebb_swipe_tracker_set_settling (self->tracker, FALSE);

  if (self->strip) {
    gtk_widget_unparent (self->strip);
    self->strip = NULL;
    self->strip_image = NULL;
  }
  gtk_widget_queue_resize (GTK_WIDGET (self));
}

static void
clear_commit (PrielSwipeBin *self)
{
  g_clear_pointer (&self->commit_title, g_free);
  g_clear_pointer (&self->commit_name, g_free);
  g_clear_pointer (&self->commit_target, g_variant_unref);
}

/* M6 and M9. Everything the handler may destroy has been let go of before it runs. */
static void
finish_commit (PrielSwipeBin *self)
{
  g_autofree char *title = g_steal_pointer (&self->commit_title);
  g_autofree char *name = g_steal_pointer (&self->commit_name);
  g_autoptr (GVariant) target = g_steal_pointer (&self->commit_target);

  g_object_ref (self);

  rest (self);
  announce (self, title);
  if (name)
    gtk_widget_activate_action_variant (GTK_WIDGET (self), name, target);
  g_object_unref (self);
}

/* ---- animation ---- */

static void
record_motion (PrielSwipeBin *self,
               gboolean       timed,
               double         from,
               double         to,
               double         velocity,
               guint          duration)
{
  self->last_collapse = timed;
  self->motion = (PrielSwipeMotion){ .running = FALSE,
                                     .timed = timed,
                                     .value_from = from,
                                     .value_to = to,
                                     .initial_velocity = velocity,
                                     .damping = timed ? 0 : 1,
                                     .mass = timed ? 0 : 1,
                                     .stiffness = timed ? 0 : 1000,
                                     .clamp = !timed,
                                     .duration = duration };
}

static void
progress_cb (double   value,
             gpointer user_data)
{
  PrielSwipeBin *self = user_data;

  self->progress = value;
  gtk_widget_queue_allocate (GTK_WIDGET (self));
}

static void
collapse_value_cb (double   value,
                   gpointer user_data)
{
  PrielSwipeBin *self = user_data;

  self->collapse = value;
  gtk_widget_queue_resize (GTK_WIDGET (self));
}

static void
collapse_done_cb (AdwAnimation *animation G_GNUC_UNUSED,
                  PrielSwipeBin          *self)
{
  self->collapse = 1;
  finish_commit (self);
}

static void
start_collapse (PrielSwipeBin *self)
{
  self->phase = PRIEL_SWIPE_PHASE_COLLAPSE;
  record_motion (self, TRUE, 0, 1, 0, 200);

  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || reduced_motion (self)) {
    self->collapse = 1;
    gtk_widget_queue_resize (GTK_WIDGET (self));
    finish_commit (self);
    return;
  }

  self->collapse_anim = adw_timed_animation_new (GTK_WIDGET (self), 0, 1, 200,
                                                 adw_callback_animation_target_new (collapse_value_cb, self, NULL));
  adw_timed_animation_set_easing (ADW_TIMED_ANIMATION (self->collapse_anim), ADW_EASE);
  g_signal_connect (self->collapse_anim, "done", G_CALLBACK (collapse_done_cb), self);
  {
    AdwAnimation *anim = g_object_ref (self->collapse_anim);

    adw_animation_play (anim);
    g_object_unref (anim);
  }
}

static void
spring_done (PrielSwipeBin *self)
{
  switch (self->phase) {
  case PRIEL_SWIPE_PHASE_CANCEL:
    rest (self);
    break;
  case PRIEL_SWIPE_PHASE_COMMIT_BACK:
    finish_commit (self);
    break;
  case PRIEL_SWIPE_PHASE_EXIT:
    start_collapse (self);
    break;
  default:
    break;
  }
}

static void
spring_done_cb (AdwAnimation *animation G_GNUC_UNUSED,
                PrielSwipeBin          *self)
{
  spring_done (self);
}

/* velocity in progress per second. The caller has set the phase. */
static void
spring_to (PrielSwipeBin *self,
           double         target,
           double         velocity)
{
  double from = self->progress;

  if (self->anim) {
    adw_animation_pause (self->anim);
    g_clear_object (&self->anim);
  }
  record_motion (self, FALSE, from, target, velocity, 0);

  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) || bin_width (self) == 0 || fabs (from - target) < 1e-6) {
    self->progress = target;
    gtk_widget_queue_allocate (GTK_WIDGET (self));
    spring_done (self);
    return;
  }

  self->anim = adw_spring_animation_new (GTK_WIDGET (self), from, target, adw_spring_params_new (1, 1, 1000),
                                         adw_callback_animation_target_new (progress_cb, self, NULL));
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (self->anim), TRUE);
  adw_spring_animation_set_initial_velocity (ADW_SPRING_ANIMATION (self->anim), velocity);
  g_signal_connect (self->anim, "done", G_CALLBACK (spring_done_cb), self);
  {
    AdwAnimation *anim = g_object_ref (self->anim);

    adw_animation_play (anim);
    g_object_unref (anim);
  }
}

/* ---- the swipe ---- */

static void
update_armed (PrielSwipeBin *self)
{
  gboolean armed = ebb_is_armed (offset_px (self), bin_width (self), &self->preset);

  set_armed (self, armed);
  if (armed && !self->armed_fired) {
    self->armed_fired = TRUE;
    fire_haptic (self, EBB_HAPTIC_ARMED);
  }
}

static void
hold_offset (PrielSwipeBin *self,
             int            offset)
{
  int width = bin_width (self);

  /* Held before the first allocation: the width is not known yet, size_allocate resolves it. */
  self->pending_offset = width > 0 ? -1 : offset;
  self->progress = width > 0 ? CLAMP ((double) offset / width, 0, 1) : 0;
  open_strip (self);
  update_armed (self);
}

/* M4 and M12: the content goes home. */
static void
cancel_swipe (PrielSwipeBin *self,
              double         velocity)
{
  if (self->phase != PRIEL_SWIPE_PHASE_DRAG && self->phase != PRIEL_SWIPE_PHASE_CANCEL)
    return;
  if (self->side == PRIEL_SWIPE_SIDE_NONE) {
    rest (self);
    return;
  }

  self->claimed = FALSE;
  self->phase = PRIEL_SWIPE_PHASE_CANCEL;
  set_armed (self, FALSE);
  spring_to (self, 0, velocity);
}

static void
release (PrielSwipeBin *self,
         double         velocity,
         EbbDevice      device)
{
  PrielSwipeAction *action;
  double            width = bin_width (self);
  double            progress_velocity;
  double           *handed;
  EbbDecision       decision;

  if (self->phase != PRIEL_SWIPE_PHASE_DRAG)
    return;
  self->claimed = FALSE;
  if (self->side == PRIEL_SWIPE_SIDE_NONE || width <= 0) {
    rest (self);
    return;
  }

  action = self->actions[side_of (self->side)];
  decision = ebb_decide (offset_px (self), velocity, width, device, &self->preset);
  if (action && priel_swipe_action_get_requires_distance (action) &&
      !ebb_is_armed (offset_px (self), width, &self->preset))
    decision = EBB_DECISION_CANCEL;

  if (device == EBB_DEVICE_TOUCHPAD)
    progress_velocity = velocity / self->preset.touchpad_base_distance;
  else
    progress_velocity = velocity / width;

  /* What the measurement reads back (demo/priel-probe.c): the velocity this release hands to the
   * spring, in px/s. Plain object data, so nothing about it is exported. */
  handed = g_new (double, 1);
  *handed = progress_velocity * width;
  g_object_set_data_full (G_OBJECT (self), "priel-release-velocity", handed, g_free);

  if (decision == EBB_DECISION_CANCEL || !action) {
    cancel_swipe (self, progress_velocity);
    return;
  }

  set_armed (self, TRUE);
  fire_haptic (self, EBB_HAPTIC_COMMIT);
  clear_commit (self);
  self->commit_title = g_strdup (priel_swipe_action_get_title (action));
  self->commit_name = g_strdup (priel_swipe_action_get_action_name (action));
  self->commit_target = priel_swipe_action_get_action_target_value (action);
  if (self->commit_target)
    g_variant_ref (self->commit_target);

  if (priel_swipe_action_get_dismisses (action)) {
    self->phase = PRIEL_SWIPE_PHASE_EXIT;
    spring_to (self, 1, progress_velocity);
  } else {
    self->phase = PRIEL_SWIPE_PHASE_COMMIT_BACK;
    spring_to (self, 0, progress_velocity);
  }
}

static void
tracker_begin_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                  int                      device,
                  PrielSwipeBin           *self)
{
  self->device = device;
  self->armed_fired = FALSE;
  self->claimed = TRUE;
  self->origin = 0;
  self->origin_pending = device != EBB_DEVICE_TOUCHPAD;
  self->base = 0;

  if (self->phase == PRIEL_SWIPE_PHASE_CANCEL) {
    double *jump = g_new (double, 1);

    /* M10: the swipe goes on from where the spring was. The probe reads the step between that and
     * the last rendered row: it must be none. */
    self->base = offset_px (self);
    *jump = abs (self->base - self->rendered);
    g_object_set_data_full (G_OBJECT (self), "priel-claim-jump", jump, g_free);
    if (self->anim) {
      adw_animation_pause (self->anim);
      g_clear_object (&self->anim);
    }
  }
  self->phase = PRIEL_SWIPE_PHASE_DRAG;
}

static void
tracker_update_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                   double                   offset,
                   int device               G_GNUC_UNUSED,
                   PrielSwipeBin           *self)
{
  double travel;

  if (!self->claimed)
    return;

  if (self->origin_pending) {
    self->origin = offset;
    self->origin_pending = FALSE;
  }

  if (self->side == PRIEL_SWIPE_SIDE_NONE) {
    double moved = offset - self->origin;

    if (moved == 0 && self->device == EBB_DEVICE_TOUCHPAD)
      return;
    self->side = (moved > 0 || (moved == 0 && offset > 0)) ? PRIEL_SWIPE_SIDE_START : PRIEL_SWIPE_SIDE_END;
  }

  travel = self->base + side_sign (self) * (offset - self->origin);
  hold_offset (self, CLAMP ((int) round (travel), 0, bin_width (self)));
}

static void
tracker_end_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                double offset            G_GNUC_UNUSED,
                double                   velocity,
                int                      device,
                PrielSwipeBin           *self)
{
  if (!self->claimed)
    return;
  release (self, side_sign (self) * velocity, device);
}

static void
tracker_cancel_cb (EbbSwipeTracker *tracker G_GNUC_UNUSED,
                   int device               G_GNUC_UNUSED,
                   PrielSwipeBin           *self)
{
  if (self->claimed)
    cancel_swipe (self, 0);
}

static void
settle_query (double  *value,
              double  *velocity,
              gpointer data)
{
  PrielSwipeBin *self = data;

  *value = offset_px (self);
  *velocity = 0;
  if (self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING)
    *velocity = adw_spring_animation_get_velocity (ADW_SPRING_ANIMATION (self->anim)) * bin_width (self);
}

/* The answer has to be there before the tracker can claim: at touch-down and at scroll-begin. */
static void
prepare_directions (PrielSwipeBin *self,
                    double         x,
                    double         y)
{
  gboolean start = FALSE, end = FALSE, settling = FALSE;

  switch (self->phase) {
  case PRIEL_SWIPE_PHASE_REST:
    start = side_ready (self, SIDE_START) && !in_back_strip (self, x, y) && !in_show_strip (self, SIDE_START, x, y);
    end = side_ready (self, SIDE_END) && !in_show_strip (self, SIDE_END, x, y);
    break;
  case PRIEL_SWIPE_PHASE_CANCEL:
    start = end = TRUE;
    settling = self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING;
    break;
  default:
    break;
  }

  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_POSITIVE, start);
  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_NEGATIVE, end);
  ebb_swipe_tracker_set_settling (self->tracker, settling);
}

static void
probe_drag_begin_cb (GtkGestureDrag *gesture G_GNUC_UNUSED,
                     double                  x,
                     double                  y,
                     PrielSwipeBin          *self)
{
  prepare_directions (self, x, y);
}

static void
guard_begin_cb (PrielSwipeBin *self)
{
  self->way = WAY_OPEN;
}

/* Decided once, by the tracker's own rule. */
static void
guard_update_cb (GtkGestureDrag *gesture G_GNUC_UNUSED,
                 double                  dx,
                 double                  dy,
                 PrielSwipeBin          *self)
{
  if (self->way == WAY_OPEN && hypot (dx, dy) >= self->preset.drag_threshold)
    self->way = fabs (dx) >= fabs (dy) ? WAY_SIDEWAYS : WAY_OTHER;
}

/* A swipe is not a tap. If the finger lifts and nobody wanted its swipe, the click of the row or of a
 * button in it still waits for the release, and a claim cancels it. A pager or a navigation view that
 * wanted the touch has claimed it by now, and this gesture was cancelled. */
static void
guard_end_cb (GtkGestureDrag *gesture,
              double dx       G_GNUC_UNUSED,
              double dy       G_GNUC_UNUSED,
              PrielSwipeBin  *self)
{
  if (self->way == WAY_SIDEWAYS)
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}

static void
probe_scroll_begin_cb (GtkEventControllerScroll *scroll G_GNUC_UNUSED,
                       PrielSwipeBin                   *self)
{
  prepare_directions (self, -1, 0);
}

void
priel_swipe_bin_prepare_touch_at (PrielSwipeBin *self,
                                  double         x,
                                  double         y)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));

  prepare_directions (self, x, y);
}

/* ---- the swipe actions ---- */

static void
swipe_action_cb (GtkWidget          *widget,
                 const char         *action_name,
                 GVariant *parameter G_GNUC_UNUSED)
{
  PrielSwipeBin    *self = PRIEL_SWIPE_BIN (widget);
  PrielSwipeAction *action = self->actions[g_str_equal (action_name, "swipe.end") ? SIDE_END : SIDE_START];

  if (action && priel_swipe_action_get_action_name (action))
    gtk_widget_activate_action_variant (widget, priel_swipe_action_get_action_name (action),
                                        priel_swipe_action_get_action_target_value (action));
}

static void
action_notify_cb (PrielSwipeAction *action,
                  GParamSpec       *pspec,
                  PrielSwipeBin    *self)
{
  const char *name = g_param_spec_get_name (pspec);

  rebuild_menu (self);
  update_swipe_actions (self);

  if (self->side != PRIEL_SWIPE_SIDE_NONE && self->actions[side_of (self->side)] == action &&
      (g_str_equal (name, "enabled") || g_str_equal (name, "action-name")))
    cancel_swipe (self, 0);
  else
    update_strip (self);
}

static void
set_action (PrielSwipeBin    *self,
            Side              side,
            PrielSwipeAction *action)
{
  if (self->actions[side] == action)
    return;

  if (self->side != PRIEL_SWIPE_SIDE_NONE && side_of (self->side) == side)
    cancel_swipe (self, 0);

  if (self->actions[side]) {
    g_signal_handlers_disconnect_by_func (self->actions[side], action_notify_cb, self);
    g_object_unref (self->actions[side]);
  }
  self->actions[side] = action ? g_object_ref (action) : NULL;
  if (action)
    g_signal_connect (action, "notify", G_CALLBACK (action_notify_cb), self);

  rebuild_menu (self);
  update_swipe_actions (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[side == SIDE_START ? PROP_START_ACTION : PROP_END_ACTION]);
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
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (widget);

  gtk_widget_measure (self->content, orientation, for_size, minimum, natural, NULL, NULL);
  *minimum_baseline = *natural_baseline = -1;

  if (orientation == GTK_ORIENTATION_VERTICAL && self->collapse > 0) {
    *minimum = (int) round (*minimum * (1 - self->collapse));
    *natural = (int) round (*natural * (1 - self->collapse));
  }
}

static void
size_allocate (GtkWidget   *widget,
               int          width,
               int          height,
               int baseline G_GNUC_UNUSED)
{
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (widget);
  int            offset = offset_px (self);
  int            sign = screen_sign (self);

  ebb_swipe_tracker_set_extent (self->tracker, width);

  if (self->pending_offset >= 0 && width > 0) {
    self->progress = CLAMP ((double) self->pending_offset / width, 0, 1);
    self->pending_offset = -1;
    update_armed (self);
    offset = offset_px (self);
  }

  if (self->side == PRIEL_SWIPE_SIDE_NONE)
    offset = 0;
  self->rendered = offset;

  /* A collapsing row is allocated less than its content's minimum: the content keeps that height
   * and the bin's clip cuts it, instead of handing GTK an allocation below the minimum. */
  int content_height = height;

  if (self->collapse > 0) {
    int content_min = 0;

    gtk_widget_measure (self->content, GTK_ORIENTATION_VERTICAL, width, &content_min, NULL, NULL, NULL);
    content_height = MAX (height, content_min);
  }

  gtk_widget_allocate (self->content, width, content_height, -1,
                       gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (sign * offset, 0)));

  if (self->strip) {
    PRIEL_SWIPE_PANE (self->strip)->right = sign < 0;
    gtk_widget_allocate (self->strip, offset, height, -1,
                         gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (sign > 0 ? 0 : width - offset, 0)));
  }
}

static void
unmap (GtkWidget *widget)
{
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (widget);

  /* M13: a committed action is never lost because its row went out of sight. */
  if (self->claimed)
    cancel_swipe (self, 0);
  if (self->anim && adw_animation_get_state (self->anim) == ADW_ANIMATION_PLAYING)
    adw_animation_skip (self->anim);
  if (self->collapse_anim && adw_animation_get_state (self->collapse_anim) == ADW_ANIMATION_PLAYING)
    adw_animation_skip (self->collapse_anim);

  GTK_WIDGET_CLASS (priel_swipe_bin_parent_class)->unmap (widget);
}

static void
direction_changed (GtkWidget                *widget,
                   GtkTextDirection previous G_GNUC_UNUSED)
{
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (widget);

  ebb_swipe_tracker_set_reversed (self->tracker, gtk_widget_get_direction (widget) == GTK_TEXT_DIR_RTL);
  cancel_swipe (self, 0);
}

static void
priel_swipe_bin_init (PrielSwipeBin *self)
{
  priel_adwaita_preset (FALSE, &self->preset);
  self->menu = g_menu_new ();
  self->pending_offset = -1;

  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);
  priel_stylesheet_add (gtk_widget_get_display (GTK_WIDGET (self)), "swipe-bin");

  self->content = pane_new ("content", FALSE);
  gtk_widget_set_parent (self->content, GTK_WIDGET (self));

  /* Both probes first, so that they answer before the tracker's own gestures can claim. */
  self->probe_drag = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->probe_drag), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->probe_drag), GTK_PHASE_CAPTURE);
  g_signal_connect (self->probe_drag, "drag-begin", G_CALLBACK (probe_drag_begin_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (self->probe_drag));

  /* On the content and not on the bin: a claim cancels the gestures of every other widget, but one of the
   * same widget would not hear that the touch is over, and the tracker would stay stuck in it. */
  self->guard = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->guard), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->guard), GTK_PHASE_CAPTURE);
  g_signal_connect_swapped (self->guard, "drag-begin", G_CALLBACK (guard_begin_cb), self);
  g_signal_connect (self->guard, "drag-update", G_CALLBACK (guard_update_cb), self);
  g_signal_connect (self->guard, "drag-end", G_CALLBACK (guard_end_cb), self);
  gtk_widget_add_controller (self->content, GTK_EVENT_CONTROLLER (self->guard));

  self->probe_scroll = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  gtk_event_controller_set_propagation_phase (self->probe_scroll, GTK_PHASE_CAPTURE);
  g_signal_connect (self->probe_scroll, "scroll-begin", G_CALLBACK (probe_scroll_begin_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), self->probe_scroll);

  self->tracker = ebb_swipe_tracker_new (GTK_WIDGET (self), GTK_ORIENTATION_HORIZONTAL, &self->preset);
  ebb_swipe_tracker_set_mouse_enabled (self->tracker, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_POSITIVE, FALSE);
  ebb_swipe_tracker_set_direction_enabled (self->tracker, EBB_SWIPE_NEGATIVE, FALSE);
  ebb_swipe_tracker_set_reversed (self->tracker, gtk_widget_get_direction (GTK_WIDGET (self)) == GTK_TEXT_DIR_RTL);
  ebb_swipe_tracker_set_settle_query (self->tracker, settle_query, self);
  g_signal_connect (self->tracker, "begin", G_CALLBACK (tracker_begin_cb), self);
  g_signal_connect (self->tracker, "update", G_CALLBACK (tracker_update_cb), self);
  g_signal_connect (self->tracker, "end", G_CALLBACK (tracker_end_cb), self);
  g_signal_connect (self->tracker, "cancel", G_CALLBACK (tracker_cancel_cb), self);

  update_swipe_actions (self);
}

static void
dispose (GObject *object)
{
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (object);

  stop_animations (self);
  g_clear_object (&self->tracker);
  for (int i = 0; i < N_SIDES; i++) {
    if (self->actions[i])
      g_signal_handlers_disconnect_by_func (self->actions[i], action_notify_cb, self);
    g_clear_object (&self->actions[i]);
  }
  clear_commit (self);
  self->child = NULL;
  g_clear_pointer (&self->strip, gtk_widget_unparent);
  g_clear_pointer (&self->content, gtk_widget_unparent);

  G_OBJECT_CLASS (priel_swipe_bin_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (object);

  g_clear_object (&self->menu);
  g_clear_pointer (&self->haptics, ebb_haptics_free);
  g_clear_pointer (&self->announcement, g_free);

  G_OBJECT_CLASS (priel_swipe_bin_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (object);

  switch (prop_id) {
  case PROP_CHILD:
    g_value_set_object (value, self->child);
    break;
  case PROP_START_ACTION:
    g_value_set_object (value, self->actions[SIDE_START]);
    break;
  case PROP_END_ACTION:
    g_value_set_object (value, self->actions[SIDE_END]);
    break;
  case PROP_MENU_MODEL:
    g_value_set_object (value, self->menu);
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
  PrielSwipeBin *self = PRIEL_SWIPE_BIN (object);

  switch (prop_id) {
  case PROP_CHILD:
    priel_swipe_bin_set_child (self, g_value_get_object (value));
    break;
  case PROP_START_ACTION:
    priel_swipe_bin_set_start_action (self, g_value_get_object (value));
    break;
  case PROP_END_ACTION:
    priel_swipe_bin_set_end_action (self, g_value_get_object (value));
    break;
  case PROP_ALLOW_MOUSE_DRAG:
    priel_swipe_bin_set_allow_mouse_drag (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_swipe_bin_class_init (PrielSwipeBinClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  widget_class->measure = measure;
  widget_class->size_allocate = size_allocate;
  widget_class->unmap = unmap;
  widget_class->direction_changed = direction_changed;

  /**
   * PrielSwipeBin:child:
   *
   * The content of the row.
   */
  props[PROP_CHILD] = g_param_spec_object ("child", NULL, NULL, GTK_TYPE_WIDGET,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeBin:start-action:
   *
   * The action at the start edge.
   *
   * Moving the content towards the end reveals it.
   */
  props[PROP_START_ACTION] = g_param_spec_object ("start-action", NULL, NULL, PRIEL_TYPE_SWIPE_ACTION,
                                                  G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeBin:end-action:
   *
   * The action at the end edge.
   */
  props[PROP_END_ACTION] = g_param_spec_object ("end-action", NULL, NULL, PRIEL_TYPE_SWIPE_ACTION,
                                                G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeBin:menu-model:
   *
   * One item for each action that has a title and an action name, start first.
   *
   * The model is never `NULL` and changes in place when an action changes. Use it in the context
   * menu of the row.
   */
  props[PROP_MENU_MODEL] = g_param_spec_object ("menu-model", NULL, NULL, G_TYPE_MENU_MODEL,
                                                G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeBin:allow-mouse-drag:
   *
   * Whether a drag with the primary mouse button moves the content.
   *
   * Mirrors `AdwSwipeTracker:allow-mouse-drag`. `FALSE` leaves a mouse to the child. A touchscreen
   * and a touchpad work either way. A change applies from the next press.
   */
  props[PROP_ALLOW_MOUSE_DRAG] = g_param_spec_boolean ("allow-mouse-drag", NULL, NULL, FALSE,
                                                       G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  gtk_widget_class_install_action (widget_class, "swipe.start", NULL, swipe_action_cb);
  gtk_widget_class_install_action (widget_class, "swipe.end", NULL, swipe_action_cb);

  gtk_widget_class_set_css_name (widget_class, "swipe-bin");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GROUP);
}

static void
add_child (GtkBuildable *buildable,
           GtkBuilder   *builder,
           GObject      *child,
           const char   *type)
{
  if (GTK_IS_WIDGET (child) && !type)
    priel_swipe_bin_set_child (PRIEL_SWIPE_BIN (buildable), GTK_WIDGET (child));
  else
    parent_buildable_iface->add_child (buildable, builder, child, type);
}

static void
priel_swipe_bin_buildable_init (GtkBuildableIface *iface)
{
  parent_buildable_iface = g_type_interface_peek_parent (iface);
  iface->add_child = add_child;
}

/* ---- public API ---- */

/**
 * priel_swipe_bin_new:
 *
 * Creates a new `PrielSwipeBin`.
 *
 * Returns: (transfer floating): the new bin
 */
GtkWidget *
priel_swipe_bin_new (void)
{
  return g_object_new (PRIEL_TYPE_SWIPE_BIN, NULL);
}

/**
 * priel_swipe_bin_get_child:
 * @self: a bin
 *
 * Gets the content.
 *
 * Returns: (transfer none) (nullable): the child
 */
GtkWidget *
priel_swipe_bin_get_child (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return self->child;
}

/**
 * priel_swipe_bin_set_child:
 * @self: a bin
 * @child: (nullable): the content
 *
 * Sets the content. A swipe in progress is cancelled.
 */
void
priel_swipe_bin_set_child (PrielSwipeBin *self,
                           GtkWidget     *child)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));
  g_return_if_fail (child == NULL || GTK_IS_WIDGET (child));

  if (self->child == child)
    return;

  cancel_swipe (self, 0);
  self->child = child;
  pane_set_child (self->content, child);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CHILD]);
}

/**
 * priel_swipe_bin_get_start_action:
 * @self: a bin
 *
 * Gets the action at the start edge.
 *
 * Returns: (transfer none) (nullable): the action
 */
PrielSwipeAction *
priel_swipe_bin_get_start_action (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return self->actions[SIDE_START];
}

/**
 * priel_swipe_bin_set_start_action:
 * @self: a bin
 * @action: (nullable): the action
 *
 * Sets the action at the start edge.
 */
void
priel_swipe_bin_set_start_action (PrielSwipeBin    *self,
                                  PrielSwipeAction *action)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));
  g_return_if_fail (action == NULL || PRIEL_IS_SWIPE_ACTION (action));

  set_action (self, SIDE_START, action);
}

/**
 * priel_swipe_bin_get_end_action:
 * @self: a bin
 *
 * Gets the action at the end edge.
 *
 * Returns: (transfer none) (nullable): the action
 */
PrielSwipeAction *
priel_swipe_bin_get_end_action (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return self->actions[SIDE_END];
}

/**
 * priel_swipe_bin_set_end_action:
 * @self: a bin
 * @action: (nullable): the action
 *
 * Sets the action at the end edge.
 */
void
priel_swipe_bin_set_end_action (PrielSwipeBin    *self,
                                PrielSwipeAction *action)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));
  g_return_if_fail (action == NULL || PRIEL_IS_SWIPE_ACTION (action));

  set_action (self, SIDE_END, action);
}

/**
 * priel_swipe_bin_get_menu_model:
 * @self: a bin
 *
 * Gets the menu that holds the actions.
 *
 * Returns: (transfer none): the menu model
 */
GMenuModel *
priel_swipe_bin_get_menu_model (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return G_MENU_MODEL (self->menu);
}

/**
 * priel_swipe_bin_get_allow_mouse_drag:
 * @self: a bin
 *
 * Gets whether a drag with the primary mouse button moves the content.
 *
 * Returns: whether a mouse drag moves the content
 */
gboolean
priel_swipe_bin_get_allow_mouse_drag (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), FALSE);

  return self->allow_mouse_drag;
}

/**
 * priel_swipe_bin_set_allow_mouse_drag:
 * @self: a bin
 * @allow_mouse_drag: whether a mouse drag moves the content
 *
 * Sets whether a drag with the primary mouse button moves the content.
 */
void
priel_swipe_bin_set_allow_mouse_drag (PrielSwipeBin *self,
                                      gboolean       allow_mouse_drag)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));

  allow_mouse_drag = !!allow_mouse_drag;
  if (self->allow_mouse_drag == allow_mouse_drag)
    return;

  self->allow_mouse_drag = allow_mouse_drag;
  ebb_swipe_tracker_set_mouse_enabled (self->tracker, allow_mouse_drag);
  /* The probe prepares the directions before the tracker's gesture: it follows the tracker. */
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->probe_drag), !allow_mouse_drag);
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->guard), !allow_mouse_drag);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ALLOW_MOUSE_DRAG]);
}

/* ---- test seam ---- */

void
priel_swipe_bin_hold (PrielSwipeBin *self,
                      PrielSwipeSide side,
                      double         offset,
                      gboolean       exited,
                      double         collapse)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));

  if (side == PRIEL_SWIPE_SIDE_NONE) {
    rest (self);
    return;
  }

  stop_animations (self);
  self->side = side;
  self->claimed = FALSE;
  self->phase = collapse > 0 ? PRIEL_SWIPE_PHASE_COLLAPSE : PRIEL_SWIPE_PHASE_DRAG;
  self->collapse = CLAMP (collapse, 0, 1);

  hold_offset (self, exited || collapse > 0 ? G_MAXINT : (int) round (offset));
  if (exited || collapse > 0) {
    self->progress = 1;
    self->armed_fired = TRUE;
  }
  gtk_widget_queue_resize (GTK_WIDGET (self));
}

void
priel_swipe_bin_release (PrielSwipeBin *self,
                         double         velocity)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));

  release (self, velocity, EBB_DEVICE_TOUCHSCREEN);
}

void
priel_swipe_bin_cancel (PrielSwipeBin *self)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));

  cancel_swipe (self, 0);
}

PrielSwipeSide
priel_swipe_bin_get_side (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), PRIEL_SWIPE_SIDE_NONE);

  return self->side;
}

void
priel_swipe_bin_prepare_touch (PrielSwipeBin *self)
{
  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));

  prepare_directions (self, -1, 0);
}

EbbSwipeTracker *
priel_swipe_bin_get_tracker (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return self->tracker;
}

PrielSwipePhase
priel_swipe_bin_get_phase (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), PRIEL_SWIPE_PHASE_REST);

  return self->phase;
}

int
priel_swipe_bin_get_offset (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), 0);

  return self->side == PRIEL_SWIPE_SIDE_NONE ? 0 : offset_px (self);
}

double
priel_swipe_bin_get_collapse (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), 0);

  return self->collapse;
}

gboolean
priel_swipe_bin_get_armed (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), FALSE);

  return self->armed;
}

gboolean
priel_swipe_bin_get_openable (PrielSwipeBin *self,
                              PrielSwipeSide side)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), FALSE);

  if (side == PRIEL_SWIPE_SIDE_NONE)
    return FALSE;
  return side_ready (self, side_of (side));
}

void
priel_swipe_bin_get_motion (PrielSwipeBin    *self,
                            PrielSwipeMotion *motion)
{
  AdwAnimation *anim;

  g_return_if_fail (PRIEL_IS_SWIPE_BIN (self));

  *motion = self->motion;
  anim = self->last_collapse ? self->collapse_anim : self->anim;
  motion->running = anim && adw_animation_get_state (anim) == ADW_ANIMATION_PLAYING;
}

GtkWidget *
priel_swipe_bin_get_strip (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return self->strip;
}

GtkWidget *
priel_swipe_bin_get_strip_image (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return self->strip_image;
}

GtkWidget *
priel_swipe_bin_get_content (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  return self->content;
}

const char *
priel_swipe_bin_get_announcement (PrielSwipeBin                     *self,
                                  GtkAccessibleAnnouncementPriority *priority)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), NULL);

  if (priority)
    *priority = self->announcement_priority;
  return self->announcement;
}

guint
priel_swipe_bin_get_announcement_count (PrielSwipeBin *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), 0);

  return self->announcement_count;
}

guint
priel_swipe_bin_get_haptic_count (PrielSwipeBin *self,
                                  int            event)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_BIN (self), 0);
  g_return_val_if_fail (event >= 0 && event < EBB_HAPTIC_N_EVENTS, 0);

  return self->haptic_count[event];
}
