/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "priel-menu-sheet.h"

G_BEGIN_DECLS

/* The test seam: the pages, and the box of the lists on the page that is shown. */
AdwNavigationView *priel_menu_sheet_get_navigation_view (PrielMenuSheet *self);
GtkWidget         *priel_menu_sheet_get_menu_box (PrielMenuSheet *self);

G_END_DECLS
