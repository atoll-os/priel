/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "priel-section-sheet.h"

G_BEGIN_DECLS

/* The test seam: the box whose children are the keys. */
GtkWidget *priel_section_sheet_get_key_box (PrielSectionSheet *self);

G_END_DECLS
