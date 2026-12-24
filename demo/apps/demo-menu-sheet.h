/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

/* The menu sheet of docs/design/menu-sheet.md on a page: one menu, which the button in the header bar
 * opens as a popover when the page is wide and as a sheet when it is narrow. */
#define DEMO_TYPE_MENU_SHEET (demo_menu_sheet_get_type ())
G_DECLARE_FINAL_TYPE (DemoMenuSheet, demo_menu_sheet, DEMO, MENU_SHEET, AdwNavigationPage)

DemoMenuSheet *demo_menu_sheet_new (void);

void demo_menu_sheet_set_mouse_drag (DemoMenuSheet *self,
                                     gboolean       mouse_drag);

G_END_DECLS
