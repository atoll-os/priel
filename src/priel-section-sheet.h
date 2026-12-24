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
#include "priel-pinned-header.h"

G_BEGIN_DECLS

#define PRIEL_TYPE_SECTION_SHEET (priel_section_sheet_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielSectionSheet, priel_section_sheet, PRIEL, SECTION_SHEET, AdwDialog)

PRIEL_API AdwDialog *priel_section_sheet_new (PrielPinnedHeader *pinned_header,
                                              GtkExpression     *expression);

PRIEL_API PrielPinnedHeader *priel_section_sheet_get_pinned_header (PrielSectionSheet *self);
PRIEL_API void               priel_section_sheet_set_pinned_header (PrielSectionSheet *self,
                                                                    PrielPinnedHeader *pinned_header);

PRIEL_API GtkExpression *priel_section_sheet_get_expression (PrielSectionSheet *self);
PRIEL_API void           priel_section_sheet_set_expression (PrielSectionSheet *self,
                                                             GtkExpression     *expression);

G_END_DECLS
