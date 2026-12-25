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

#define PRIEL_TYPE_CONTEXT_BIN (priel_context_bin_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielContextBin, priel_context_bin, PRIEL, CONTEXT_BIN, GtkWidget)

PRIEL_API GtkWidget *priel_context_bin_new (void);

PRIEL_API GtkWidget *priel_context_bin_get_child (PrielContextBin *self);
PRIEL_API void       priel_context_bin_set_child (PrielContextBin *self,
                                                  GtkWidget       *child);

PRIEL_API GMenuModel *priel_context_bin_get_menu_model (PrielContextBin *self);
PRIEL_API void        priel_context_bin_set_menu_model (PrielContextBin *self,
                                                        GMenuModel      *menu_model);

PRIEL_API gboolean priel_context_bin_get_sheet (PrielContextBin *self);
PRIEL_API void     priel_context_bin_set_sheet (PrielContextBin *self,
                                                gboolean         sheet);

PRIEL_API const char *priel_context_bin_get_sheet_title (PrielContextBin *self);
PRIEL_API void        priel_context_bin_set_sheet_title (PrielContextBin *self,
                                                         const char      *title);

PRIEL_API void priel_context_bin_add_action_group (PrielContextBin *self,
                                                   const char      *prefix,
                                                   GActionGroup    *group);

PRIEL_API void priel_context_bin_popup (PrielContextBin *self);
PRIEL_API void priel_context_bin_popdown (PrielContextBin *self);

G_END_DECLS
