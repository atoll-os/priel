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

#define PRIEL_TYPE_PINNED_HEADER (priel_pinned_header_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielPinnedHeader, priel_pinned_header, PRIEL, PINNED_HEADER, GtkWidget)

PRIEL_API GtkWidget *priel_pinned_header_new (void);

PRIEL_API GtkListView *priel_pinned_header_get_child (PrielPinnedHeader *self);
PRIEL_API void         priel_pinned_header_set_child (PrielPinnedHeader *self,
                                                      GtkListView       *child);

PRIEL_API void priel_pinned_header_scroll_to_section (PrielPinnedHeader *self,
                                                      guint              position);

G_END_DECLS
