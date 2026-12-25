/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "priel-scroll-view.h"

G_BEGIN_DECLS

/*
 * The test seam (docs/design/scroll-view.md, "API"): hold an overdrag without a touch, start a
 * fling at a finger velocity, and read back what the view does per axis.
 */

typedef enum {
  PRIEL_SCROLL_MOTION_NONE,
  PRIEL_SCROLL_MOTION_DRAG,
  PRIEL_SCROLL_MOTION_FLING,
  PRIEL_SCROLL_MOTION_SPRING_BACK,
  PRIEL_SCROLL_MOTION_BOUNCE,
  PRIEL_SCROLL_MOTION_SCROLL_TO,
} PrielScrollMotion;

/* Overdrag in px: negative before the start, positive past the end. 0 lets go without a spring. */
void priel_scroll_view_hold_overdrag (PrielScrollView *self,
                                      GtkOrientation   orientation,
                                      double           overdrag);
/* The finger lets go of a held overdrag; velocity is the finger's, px/s, down and right positive. */
void priel_scroll_view_release_overdrag (PrielScrollView *self,
                                         GtkOrientation   orientation,
                                         double           velocity);
/* A fling at the finger's velocity, px/s, down and right positive, without a touch. */
void priel_scroll_view_start_fling (PrielScrollView *self,
                                    GtkOrientation   orientation,
                                    double           velocity);

/* Leaves the touch that is down to somebody else, unless it scrolls already. */
void priel_scroll_view_leave_drag (PrielScrollView *self);

/* Ends whatever moves the content (a fling, a settle, a scroll to a position) where it stands. */
void priel_scroll_view_stop (PrielScrollView *self);
/* Scrolls to VALUE on the spring of a page push: it follows the adjustment's own clamping, stops
 * at once on a touch, and jumps under reduced motion or with animations off. A fling or a settle
 * running is ended first. */
void priel_scroll_view_scroll_to (PrielScrollView *self,
                                  GtkOrientation   orientation,
                                  double           value);

/* Displacement of the internal window, unrounded px, down and right positive. */
double            priel_scroll_view_get_displacement (PrielScrollView *self,
                                                      GtkOrientation   orientation);
PrielScrollMotion priel_scroll_view_get_motion (PrielScrollView *self,
                                                GtkOrientation   orientation);
/* The running fling's velocity, px/s, finger direction; 0 when none. */
double priel_scroll_view_get_fling_velocity (PrielScrollView *self,
                                             GtkOrientation   orientation);
/* Whether the press feedback of the touched row is held back. */
gboolean priel_scroll_view_get_press_held (PrielScrollView *self);
/* Widgets the touch-hover clear has looked at since the view was made, over every touch. */
guint priel_scroll_view_get_hover_visits (PrielScrollView *self);

GtkWidget *priel_scroll_view_get_window (PrielScrollView *self);

/*
 * Of the pane's translation, the part that stands for value the child rounded away, px, down and
 * right positive (docs/design/scroll-view.md, "What the child rounds away"). It moves the content
 * and nothing else: a widget inside the pane that holds a place of its own against the viewport,
 * as PrielPinnedHeader's copy does, takes it back out.
 */
double priel_scroll_view_get_content_carry (PrielScrollView *self,
                                            GtkOrientation   orientation);

G_END_DECLS
