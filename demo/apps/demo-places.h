/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

/* PrielAdaptivePane as a popover on a page: the places of a weather app, which the button in the header
 * bar opens as a popover when the page is wide and as a sheet when it is narrow. */
#define DEMO_TYPE_PLACES (demo_places_get_type ())
G_DECLARE_FINAL_TYPE (DemoPlaces, demo_places, DEMO, PLACES, AdwNavigationPage)

DemoPlaces *demo_places_new (void);

void demo_places_set_mouse_drag (DemoPlaces *self,
                                 gboolean    mouse_drag);

G_END_DECLS
