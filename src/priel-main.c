/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-main.h"

#include <adwaita.h>

#include "priel-stylesheet-private.h"

/**
 * priel_init:
 *
 * Loads Priel's style classes for the default display.
 *
 * Every widget of Priel does this on its own. An app calls it in its `startup` handler when it wants
 * a style class before its first widget of Priel is shown, or without one.
 *
 * It also calls [func@Adw.init], and calling it again does nothing.
 *
 * ## Style classes
 *
 * `.priel-touch`, on a widget around a header bar, gives the buttons in the bar 44 px for a finger.
 * They look as before, and the bar keeps its height. It is for a narrow window: give it to a widget that
 * has no classes of its own, such as an [class@Adw.NavigationView], and take it away in a wide window
 * with an [class@Adw.Breakpoint]:
 *
 * ```xml
 * <object class="AdwBreakpoint">
 *   <condition>min-width: 600sp</condition>
 *   <setter object="navigation_view" property="css-classes">wide</setter>
 * </object>
 * ```
 *
 * `wide` is no style class. The setter needs a name, as libadwaita refuses an empty one.
 */
void
priel_init (void)
{
  GdkDisplay *display;

  adw_init ();

  display = gdk_display_get_default ();
  if (display)
    priel_stylesheet_add (display, "tokens");
}
