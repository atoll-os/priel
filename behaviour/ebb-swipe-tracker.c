/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "ebb-swipe-tracker.h"

#include <math.h>

#include "ebb-swipe-tracker-private.h"
#include "ebb-velocity.h"

struct _EbbSwipeTracker
{
  GObject parent_instance;

  GtkWidget          *widget;
  GtkOrientation      orientation;
  EbbPreset           preset;
  GtkGesture         *drag;
  GtkEventController *scroll;

  gboolean enabled[2]; /* indexed by EbbSwipeDirection */
  gboolean reversed;
  double   extent;

  EbbSwipeState state;
  EbbDevice     device;
  double        offset;
  double        prev_offset;
  EbbVelocity   velocity;

  gboolean       settling;
  EbbSettleQuery query;
  gpointer       query_data;
};

G_DEFINE_FINAL_TYPE (EbbSwipeTracker, ebb_swipe_tracker, G_TYPE_OBJECT)

enum {
  SIGNAL_BEGIN,
  SIGNAL_UPDATE,
  SIGNAL_END,
  SIGNAL_CANCEL,
  SIGNAL_INTERRUPT,
  N_SIGNALS,
};

static guint signals[N_SIGNALS];

static gboolean
is_vertical (EbbSwipeTracker *self)
{
  return self->orientation == GTK_ORIENTATION_VERTICAL;
}

static double
axis_extent (EbbSwipeTracker *self)
{
  if (self->extent > 0)
    return self->extent;
  if (!self->widget)
    return 0;
  return is_vertical (self) ? gtk_widget_get_height (self->widget) : gtk_widget_get_width (self->widget);
}

static void
start_session (EbbSwipeTracker *self,
               EbbDevice        device)
{
  if (self->settling && self->query) {
    double value = 0, velocity = 0;

    self->settling = FALSE;
    self->query (&value, &velocity, self->query_data);
    g_signal_emit (self, signals[SIGNAL_INTERRUPT], 0, value, velocity);
  }

  self->device = device;
  self->offset = 0;
  self->prev_offset = 0;
  ebb_velocity_reset (&self->velocity);
}

static void
claim (EbbSwipeTracker *self)
{
  self->state = EBB_SWIPE_STATE_ACTIVE;
  g_signal_emit (self, signals[SIGNAL_BEGIN], 0, (int) self->device);
}

EbbSwipeState
ebb_swipe_tracker_get_state (EbbSwipeTracker *self)
{
  return self->state;
}

void
ebb_swipe_tracker_feed_begin (EbbSwipeTracker *self,
                              EbbDevice        device,
                              double           time_ms)
{
  if (self->state != EBB_SWIPE_STATE_IDLE)
    ebb_swipe_tracker_feed_cancel (self);

  start_session (self, device);
  self->state = EBB_SWIPE_STATE_PENDING;
  /* AdwSwipeTracker's history (drag_update_cb, :670) has no touch-down record. */
  if (!self->velocity.from_release)
    ebb_velocity_add (&self->velocity, time_ms, 0);
}

EbbSwipeState
ebb_swipe_tracker_feed_update (EbbSwipeTracker *self,
                               double           dx,
                               double           dy,
                               double           time_ms)
{
  double axis, cross, offset;

  if (self->state == EBB_SWIPE_STATE_IDLE || self->state == EBB_SWIPE_STATE_REJECTED ||
      self->device != EBB_DEVICE_TOUCHSCREEN)
    return self->state;

  axis = is_vertical (self) ? dy : dx;
  cross = is_vertical (self) ? dx : dy;
  offset = self->reversed ? -axis : axis;

  ebb_velocity_add (&self->velocity, time_ms, offset - self->prev_offset);
  self->prev_offset = offset;
  self->offset = offset;

  if (self->state == EBB_SWIPE_STATE_PENDING) {
    if (hypot (dx, dy) < self->preset.drag_threshold - 1e-9)
      return self->state;

    if (fabs (axis) < fabs (cross) || !self->enabled[offset > 0]) {
      self->state = EBB_SWIPE_STATE_REJECTED;
      return self->state;
    }
    claim (self);
  }

  g_signal_emit (self, signals[SIGNAL_UPDATE], 0, offset, (int) self->device);
  return self->state;
}

EbbSwipeState
ebb_swipe_tracker_feed_scroll (EbbSwipeTracker *self,
                               double           dx,
                               double           dy,
                               double           time_ms)
{
  double delta = is_vertical (self) ? dy : dx;
  double cross = is_vertical (self) ? dx : dy;
  double step, base;

  if (self->state == EBB_SWIPE_STATE_REJECTED || self->state == EBB_SWIPE_STATE_PENDING ||
      (self->state == EBB_SWIPE_STATE_ACTIVE && self->device != EBB_DEVICE_TOUCHPAD))
    return self->state;

  /* Scrolling right moves the content left, like a finger dragging left: against the axis. */
  step = self->reversed ? delta : -delta;

  if (self->state == EBB_SWIPE_STATE_IDLE) {
    if (fabs (delta) < 1e-9)
      return self->state;

    if (fabs (delta) < fabs (cross) * self->preset.touchpad_orientation_factor ||
        !self->enabled[step > 0]) {
      /* The refusal lasts until this scroll ends, and only a touchpad's session ends with one. */
      self->device = EBB_DEVICE_TOUCHPAD;
      self->state = EBB_SWIPE_STATE_REJECTED;
      return self->state;
    }

    start_session (self, EBB_DEVICE_TOUCHPAD);
    claim (self);
  }

  base = self->preset.touchpad_base_distance > 0 ? self->preset.touchpad_base_distance : 1;

  /* The velocity stays in scroll units, as AdwSwipeTracker's does; only the offset is in px. */
  ebb_velocity_add (&self->velocity, time_ms, step);
  self->offset += step / base * axis_extent (self);

  g_signal_emit (self, signals[SIGNAL_UPDATE], 0, self->offset, (int) self->device);
  return self->state;
}

void
ebb_swipe_tracker_feed_end (EbbSwipeTracker *self,
                            double           time_ms)
{
  if (self->state == EBB_SWIPE_STATE_ACTIVE) {
    double velocity = ebb_velocity_get (&self->velocity, time_ms);

    self->state = EBB_SWIPE_STATE_IDLE;
    g_signal_emit (self, signals[SIGNAL_END], 0, self->offset, velocity, (int) self->device);
  }
  self->state = EBB_SWIPE_STATE_IDLE;
}

void
ebb_swipe_tracker_feed_cancel (EbbSwipeTracker *self)
{
  if (self->state == EBB_SWIPE_STATE_ACTIVE) {
    self->state = EBB_SWIPE_STATE_IDLE;
    g_signal_emit (self, signals[SIGNAL_CANCEL], 0, (int) self->device);
  }
  self->state = EBB_SWIPE_STATE_IDLE;
}

static void
drag_begin_cb (GtkGestureDrag  *gesture,
               double start_x   G_GNUC_UNUSED,
               double start_y   G_GNUC_UNUSED,
               EbbSwipeTracker *self)
{
  ebb_swipe_tracker_feed_begin (self, EBB_DEVICE_TOUCHSCREEN,
                                gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture)));
}

static void
drag_update_cb (GtkGestureDrag  *gesture,
                double           offset_x,
                double           offset_y,
                EbbSwipeTracker *self)
{
  EbbSwipeState before = self->state;
  EbbSwipeState after = ebb_swipe_tracker_feed_update (
      self, offset_x, offset_y, gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture)));

  if (after == EBB_SWIPE_STATE_REJECTED)
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
  else if (before == EBB_SWIPE_STATE_PENDING && after == EBB_SWIPE_STATE_ACTIVE)
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}

static void
drag_end_cb (GtkGestureDrag  *gesture,
             double offset_x  G_GNUC_UNUSED,
             double offset_y  G_GNUC_UNUSED,
             EbbSwipeTracker *self)
{
  ebb_swipe_tracker_feed_end (self, gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture)));
}

static void
drag_cancel_cb (GtkGesture *gesture        G_GNUC_UNUSED,
                GdkEventSequence *sequence G_GNUC_UNUSED,
                EbbSwipeTracker           *self)
{
  ebb_swipe_tracker_feed_cancel (self);
}

static gboolean
is_touchpad (GtkEventController *controller)
{
  GdkDevice *device = gtk_event_controller_get_current_event_device (controller);

  return device && gdk_device_get_source (device) == GDK_SOURCE_TOUCHPAD;
}

static gboolean
scroll_cb (GtkEventControllerScroll *controller,
           double                    dx,
           double                    dy,
           EbbSwipeTracker          *self)
{
  if (!is_touchpad (GTK_EVENT_CONTROLLER (controller)))
    return GDK_EVENT_PROPAGATE;

  return ebb_swipe_tracker_feed_scroll (
             self, dx, dy, gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (controller))) ==
         EBB_SWIPE_STATE_ACTIVE;
}

static void
scroll_end_cb (GtkEventControllerScroll *controller,
               EbbSwipeTracker          *self)
{
  if (self->device == EBB_DEVICE_TOUCHPAD)
    ebb_swipe_tracker_feed_end (
        self, gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (controller)));
}

static void
widget_gone_cb (gpointer                      data,
                GObject *where_the_object_was G_GNUC_UNUSED)
{
  EbbSwipeTracker *self = data;

  self->widget = NULL;
}

static void
ebb_swipe_tracker_dispose (GObject *object)
{
  EbbSwipeTracker *self = EBB_SWIPE_TRACKER (object);

  if (self->drag)
    g_signal_handlers_disconnect_by_data (self->drag, self);
  if (self->scroll)
    g_signal_handlers_disconnect_by_data (self->scroll, self);

  if (self->widget) {
    if (self->drag)
      gtk_widget_remove_controller (self->widget, GTK_EVENT_CONTROLLER (self->drag));
    if (self->scroll)
      gtk_widget_remove_controller (self->widget, self->scroll);
    g_object_weak_unref (G_OBJECT (self->widget), widget_gone_cb, self);
    self->widget = NULL;
  }

  g_clear_object (&self->drag);
  g_clear_object (&self->scroll);
  self->state = EBB_SWIPE_STATE_IDLE;
  self->query = NULL;

  G_OBJECT_CLASS (ebb_swipe_tracker_parent_class)->dispose (object);
}

static void
ebb_swipe_tracker_class_init (EbbSwipeTrackerClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->dispose = ebb_swipe_tracker_dispose;

  signals[SIGNAL_BEGIN] = g_signal_new ("begin", EBB_TYPE_SWIPE_TRACKER, G_SIGNAL_RUN_LAST, 0,
                                        NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT);
  signals[SIGNAL_UPDATE] = g_signal_new ("update", EBB_TYPE_SWIPE_TRACKER, G_SIGNAL_RUN_LAST, 0,
                                         NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_DOUBLE, G_TYPE_INT);
  signals[SIGNAL_END] = g_signal_new ("end", EBB_TYPE_SWIPE_TRACKER, G_SIGNAL_RUN_LAST, 0,
                                      NULL, NULL, NULL, G_TYPE_NONE, 3, G_TYPE_DOUBLE, G_TYPE_DOUBLE,
                                      G_TYPE_INT);
  signals[SIGNAL_CANCEL] = g_signal_new ("cancel", EBB_TYPE_SWIPE_TRACKER, G_SIGNAL_RUN_LAST, 0,
                                         NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_INT);
  signals[SIGNAL_INTERRUPT] = g_signal_new ("interrupt", EBB_TYPE_SWIPE_TRACKER, G_SIGNAL_RUN_LAST, 0,
                                            NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_DOUBLE, G_TYPE_DOUBLE);
}

static void
ebb_swipe_tracker_init (EbbSwipeTracker *self)
{
  self->enabled[EBB_SWIPE_NEGATIVE] = TRUE;
  self->enabled[EBB_SWIPE_POSITIVE] = TRUE;
}

EbbSwipeTracker *
ebb_swipe_tracker_new (GtkWidget       *widget,
                       GtkOrientation   orientation,
                       const EbbPreset *preset)
{
  EbbSwipeTracker *self = g_object_new (EBB_TYPE_SWIPE_TRACKER, NULL);

  self->orientation = orientation;
  self->preset = *preset;
  ebb_velocity_init (&self->velocity, preset->estimator, preset->velocity_window_ms,
                     preset->velocity_idle_gap_ms);
  self->velocity.from_release = preset->velocity_from_release;

  if (!widget)
    return self;

  self->widget = widget;
  g_object_weak_ref (G_OBJECT (widget), widget_gone_cb, self);

  /* Touch only, in the bubble phase like AdwSwipeTracker's: a child that handles the touch first
   * keeps it. */
  self->drag = gtk_gesture_drag_new ();
  gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->drag), TRUE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (self->drag), GTK_PHASE_BUBBLE);
  g_signal_connect (self->drag, "drag-begin", G_CALLBACK (drag_begin_cb), self);
  g_signal_connect (self->drag, "drag-update", G_CALLBACK (drag_update_cb), self);
  g_signal_connect (self->drag, "drag-end", G_CALLBACK (drag_end_cb), self);
  g_signal_connect (self->drag, "cancel", G_CALLBACK (drag_cancel_cb), self);
  gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (g_object_ref (self->drag)));

  self->scroll = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  g_signal_connect (self->scroll, "scroll", G_CALLBACK (scroll_cb), self);
  g_signal_connect (self->scroll, "scroll-end", G_CALLBACK (scroll_end_cb), self);
  gtk_widget_add_controller (widget, g_object_ref (self->scroll));

  return self;
}

void
ebb_swipe_tracker_set_direction_enabled (EbbSwipeTracker  *self,
                                         EbbSwipeDirection direction,
                                         gboolean          enabled)
{
  self->enabled[direction] = enabled;
}

void
ebb_swipe_tracker_set_reversed (EbbSwipeTracker *self,
                                gboolean         reversed)
{
  self->reversed = reversed;
}

void
ebb_swipe_tracker_set_mouse_enabled (EbbSwipeTracker *self,
                                     gboolean         enabled)
{
  if (self->drag)
    gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->drag), !enabled);
}

void
ebb_swipe_tracker_set_extent (EbbSwipeTracker *self,
                              double           extent)
{
  self->extent = extent;
}

void
ebb_swipe_tracker_set_settle_query (EbbSwipeTracker *self,
                                    EbbSettleQuery   query,
                                    gpointer         user_data)
{
  self->query = query;
  self->query_data = user_data;
}

void
ebb_swipe_tracker_set_settling (EbbSwipeTracker *self,
                                gboolean         settling)
{
  self->settling = settling;
}
