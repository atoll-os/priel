/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-apps.h"

#include <glib/gi18n.h>

#include "demo-clock.h"
#include "apps/demo-adaptive-pane.h"
#include "apps/demo-composer.h"
#include "apps/demo-filter-chip.h"
#include "apps/demo-menu-sheet.h"
#include "apps/demo-messages.h"
#include "demo-contacts.h"
#include "demo-settings.h"
#include "apps/demo-photos.h"
#include "apps/demo-places.h"

/* The constructors and mouse-drag setters return and take their own type; the casts hide that from
 * the table, so a row stays one line of plain names. */
#define NEW(fn) ((AdwNavigationPage * (*) (void) ) (GCallback) (fn))
#define MOUSE_DRAG(fn) ((void (*) (AdwNavigationPage *, gboolean)) (GCallback) (fn))

static const DemoApp apps[] = {
  { "contacts", N_ ("Contacts"), N_ ("People, favourites and recent calls"), "x-office-address-book-symbolic",
    NEW (demo_contacts_new), MOUSE_DRAG (demo_contacts_set_mouse_drag) },
  { "clock", N_ ("Clock"), N_ ("Alarms, world clocks, timer and stopwatch"), "org.gnome.clocks-symbolic",
    NEW (demo_clock_new), MOUSE_DRAG (demo_clock_set_mouse_drag) },
  { "settings", N_ ("Settings"), N_ ("Wi-Fi, display, sound and more"), "emblem-system-symbolic",
    NEW (demo_settings_new), MOUSE_DRAG (demo_settings_set_mouse_drag) },
  { "messages", N_ ("Messages"), N_ ("Conversations, bubbles and archive"), "chat-message-new-symbolic",
    NEW (demo_messages_new), MOUSE_DRAG (demo_messages_set_mouse_drag) },
  { "photos", N_ ("Photos"), N_ ("Photos by month, with a viewer you swipe and zoom"), "image-x-generic-symbolic",
    NEW (demo_photos_new), MOUSE_DRAG (demo_photos_set_mouse_drag) },
  { "composer", N_ ("Composer"), N_ ("A message entry that grows, with an action button"), "mail-send-symbolic",
    NEW (demo_composer_new), MOUSE_DRAG (demo_composer_set_mouse_drag) },
  { "filter-chip", N_ ("Filter chip"), N_ ("Chips that toggle a filter, some you can remove"), "funnel-symbolic",
    NEW (demo_filter_chip_new), MOUSE_DRAG (demo_filter_chip_set_mouse_drag) },
  { "adaptive-pane", N_ ("Adaptive pane"), N_ ("A detail that is a sheet, a dialog or a side pane"), "sidebar-show-right-symbolic",
    NEW (demo_adaptive_pane_new), MOUSE_DRAG (demo_adaptive_pane_set_mouse_drag) },
  { "menu-sheet", N_ ("Menu sheet"), N_ ("A menu that is a popover or, on a phone, a sheet"), "view-more-symbolic",
    NEW (demo_menu_sheet_new), MOUSE_DRAG (demo_menu_sheet_set_mouse_drag) },
  { "places", N_ ("Places"), N_ ("A list to choose from, as a popover or, on a phone, a sheet"), "mark-location-symbolic",
    NEW (demo_places_new), MOUSE_DRAG (demo_places_set_mouse_drag) },
};

guint
demo_apps_get_n (void)
{
  return G_N_ELEMENTS (apps);
}

const DemoApp *
demo_apps_get (guint position)
{
  return position < G_N_ELEMENTS (apps) ? &apps[position] : NULL;
}

const DemoApp *
demo_apps_find (const char *id)
{
  for (guint i = 0; id && i < G_N_ELEMENTS (apps); i++) {
    if (g_str_equal (apps[i].id, id))
      return &apps[i];
  }

  return NULL;
}
