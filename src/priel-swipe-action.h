/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#if !defined(_PRIEL_INSIDE) && !defined(PRIEL_COMPILATION)
#error "Only <priel.h> can be included directly."
#endif

#include <gtk/gtk.h>

#include "priel-macros.h"

G_BEGIN_DECLS

#define PRIEL_TYPE_SWIPE_ACTION (priel_swipe_action_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielSwipeAction, priel_swipe_action, PRIEL, SWIPE_ACTION, GObject)

typedef enum {
  PRIEL_SWIPE_ROLE_ACCENT,
  PRIEL_SWIPE_ROLE_DESTRUCTIVE,
  PRIEL_SWIPE_ROLE_SUCCESS,
  PRIEL_SWIPE_ROLE_WARNING,
} PrielSwipeRole;

#define PRIEL_TYPE_SWIPE_ROLE (priel_swipe_role_get_type ())

PRIEL_API GType priel_swipe_role_get_type (void) G_GNUC_CONST;

PRIEL_API PrielSwipeAction *priel_swipe_action_new (void);

PRIEL_API const char *priel_swipe_action_get_title (PrielSwipeAction *self);
PRIEL_API void        priel_swipe_action_set_title (PrielSwipeAction *self,
                                                    const char       *title);

PRIEL_API const char *priel_swipe_action_get_icon_name (PrielSwipeAction *self);
PRIEL_API void        priel_swipe_action_set_icon_name (PrielSwipeAction *self,
                                                        const char       *icon_name);

PRIEL_API const char *priel_swipe_action_get_action_name (PrielSwipeAction *self);
PRIEL_API void        priel_swipe_action_set_action_name (PrielSwipeAction *self,
                                                          const char       *action_name);

PRIEL_API GVariant *priel_swipe_action_get_action_target_value (PrielSwipeAction *self);
PRIEL_API void      priel_swipe_action_set_action_target_value (PrielSwipeAction *self,
                                                                GVariant         *action_target);
PRIEL_API void      priel_swipe_action_set_action_target (PrielSwipeAction *self,
                                                          const char       *format_string,
                                                          ...);
PRIEL_API void      priel_swipe_action_set_detailed_action_name (PrielSwipeAction *self,
                                                                 const char       *detailed_action_name);

PRIEL_API PrielSwipeRole priel_swipe_action_get_role (PrielSwipeAction *self);
PRIEL_API void           priel_swipe_action_set_role (PrielSwipeAction *self,
                                                      PrielSwipeRole    role);

PRIEL_API gboolean priel_swipe_action_get_dismisses (PrielSwipeAction *self);
PRIEL_API void     priel_swipe_action_set_dismisses (PrielSwipeAction *self,
                                                     gboolean          dismisses);

PRIEL_API gboolean priel_swipe_action_get_requires_distance (PrielSwipeAction *self);
PRIEL_API void     priel_swipe_action_set_requires_distance (PrielSwipeAction *self,
                                                             gboolean          requires_distance);

PRIEL_API gboolean priel_swipe_action_get_enabled (PrielSwipeAction *self);
PRIEL_API void     priel_swipe_action_set_enabled (PrielSwipeAction *self,
                                                   gboolean          enabled);

G_END_DECLS
