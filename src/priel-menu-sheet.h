/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#if !defined(_PRIEL_INSIDE) && !defined(PRIEL_COMPILATION)
#error "Only <priel.h> can be included directly."
#endif

#include <adwaita.h>

#include "priel-macros.h"

G_BEGIN_DECLS

#define PRIEL_TYPE_MENU_SHEET (priel_menu_sheet_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielMenuSheet, priel_menu_sheet, PRIEL, MENU_SHEET, AdwDialog)

PRIEL_API AdwDialog *priel_menu_sheet_new (GMenuModel *menu_model);

PRIEL_API GMenuModel *priel_menu_sheet_get_menu_model (PrielMenuSheet *self);
PRIEL_API void        priel_menu_sheet_set_menu_model (PrielMenuSheet *self,
                                                       GMenuModel     *menu_model);

PRIEL_API void priel_menu_sheet_add_action_group (PrielMenuSheet *self,
                                                  const char     *prefix,
                                                  GActionGroup   *group);

PRIEL_API void priel_menu_sheet_set_custom_child (PrielMenuSheet *self,
                                                  const char     *id,
                                                  GtkWidget      *child);

G_END_DECLS
