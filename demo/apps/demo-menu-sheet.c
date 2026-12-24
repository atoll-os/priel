/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-menu-sheet.h"

#include <glib/gi18n.h>
#include <priel.h>

struct _DemoMenuSheet
{
  AdwNavigationPage parent_instance;

  GtkWidget          *status;
  GMenuModel         *menu;
  GSimpleActionGroup *actions;
};

G_DEFINE_FINAL_TYPE (DemoMenuSheet, demo_menu_sheet, ADW_TYPE_NAVIGATION_PAGE)

void
demo_menu_sheet_set_mouse_drag (DemoMenuSheet *self G_GNUC_UNUSED,
                                gboolean mouse_drag G_GNUC_UNUSED)
{
}

/* What the actions say, by the target of the menu items. */
static const char *choices[] = { N_ ("Opened"), N_ ("Renamed"), N_ ("Sent by mail"), N_ ("Sent to a device nearby") };

static void
chosen_cb (GSimpleAction *action G_GNUC_UNUSED,
           GVariant             *parameter,
           gpointer              user_data)
{
  DemoMenuSheet *self = user_data;

  adw_status_page_set_description (ADW_STATUS_PAGE (self->status), _ (choices[g_variant_get_int32 (parameter)]));
}

static GMenuModel *
create_menu (void)
{
  g_autoptr (GMenu) menu = g_menu_new ();
  g_autoptr (GMenu) file = g_menu_new ();
  g_autoptr (GMenu) share = g_menu_new ();
  g_autoptr (GMenu) view = g_menu_new ();

  g_menu_append (file, _ ("_Open"), "file.choose(0)");
  g_menu_append (file, _ ("_Rename"), "file.choose(1)");
  g_menu_append (file, _ ("_Paste"), "file.paste");
  g_menu_append (share, _ ("_Mail"), "file.choose(2)");
  g_menu_append (share, _ ("_Nearby"), "file.choose(3)");
  g_menu_append_submenu (file, _ ("_Share"), G_MENU_MODEL (share));
  g_menu_append_section (menu, NULL, G_MENU_MODEL (file));
  g_menu_append (view, _ ("By _Name"), "file.sort::name");
  g_menu_append (view, _ ("By _Size"), "file.sort::size");
  g_menu_append (view, _ ("Show _Hidden Files"), "file.hidden");
  g_menu_append_section (menu, _ ("Sort"), G_MENU_MODEL (view));
  return G_MENU_MODEL (g_steal_pointer (&menu));
}

static void
sheet_button_cb (GtkWidget     *button,
                 DemoMenuSheet *self)
{
  AdwDialog *sheet = priel_menu_sheet_new (self->menu);

  priel_menu_sheet_add_action_group (PRIEL_MENU_SHEET (sheet), "file", G_ACTION_GROUP (self->actions));
  adw_dialog_set_title (sheet, _ ("Harbour.odt"));
  adw_dialog_present (sheet, button);
}

static void
set_visible_when (AdwBreakpoint *breakpoint,
                  GtkWidget     *widget,
                  gboolean       visible)
{
  GValue value = G_VALUE_INIT;

  g_value_init (&value, G_TYPE_BOOLEAN);
  g_value_set_boolean (&value, visible);
  adw_breakpoint_add_setter (breakpoint, G_OBJECT (widget), "visible", &value);
  g_value_unset (&value);
}

static void
demo_menu_sheet_init (DemoMenuSheet *self)
{
  static const GActionEntry entries[] = {
    { .name = "choose", .parameter_type = "i", .activate = chosen_cb },
    { .name = "paste" },
    { .name = "sort", .parameter_type = "s", .state = "'name'" },
    { .name = "hidden", .state = "false" },
  };
  GtkWidget     *toolbar = adw_toolbar_view_new ();
  GtkWidget     *header = adw_header_bar_new ();
  GtkWidget     *bin = adw_breakpoint_bin_new ();
  GtkWidget     *popover_button = gtk_menu_button_new ();
  GtkWidget     *sheet_button = gtk_button_new_from_icon_name ("view-more-symbolic");
  AdwBreakpoint *wide = adw_breakpoint_new (adw_breakpoint_condition_parse ("min-width: 600sp"));

  adw_navigation_page_set_title (ADW_NAVIGATION_PAGE (self), _ ("Menu sheet"));
  adw_navigation_page_set_tag (ADW_NAVIGATION_PAGE (self), "menu-sheet");

  self->actions = g_simple_action_group_new ();
  g_action_map_add_action_entries (G_ACTION_MAP (self->actions), entries, G_N_ELEMENTS (entries), self);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (self->actions), "paste")), FALSE);
  gtk_widget_insert_action_group (GTK_WIDGET (self), "file", G_ACTION_GROUP (self->actions));
  self->menu = create_menu ();

  gtk_menu_button_set_icon_name (GTK_MENU_BUTTON (popover_button), "view-more-symbolic");
  gtk_menu_button_set_menu_model (GTK_MENU_BUTTON (popover_button), self->menu);
  gtk_widget_set_tooltip_text (popover_button, _ ("File Menu"));
  gtk_widget_set_visible (popover_button, FALSE);
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), popover_button);
  gtk_widget_set_tooltip_text (sheet_button, _ ("File Menu"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (sheet_button), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, TRUE, -1);
  g_signal_connect (sheet_button, "clicked", G_CALLBACK (sheet_button_cb), self);
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), sheet_button);

  self->status = adw_status_page_new ();
  adw_status_page_set_icon_name (ADW_STATUS_PAGE (self->status), "text-x-generic-symbolic");
  adw_status_page_set_title (ADW_STATUS_PAGE (self->status), _ ("Harbour.odt"));
  adw_status_page_set_description (ADW_STATUS_PAGE (self->status), _ ("Open the menu at the top, then make the window wider"));

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), self->status);

  gtk_widget_set_size_request (bin, 360, 294);
  adw_breakpoint_bin_set_child (ADW_BREAKPOINT_BIN (bin), toolbar);
  set_visible_when (wide, popover_button, TRUE);
  set_visible_when (wide, sheet_button, FALSE);
  adw_breakpoint_bin_add_breakpoint (ADW_BREAKPOINT_BIN (bin), wide);
  adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), bin);
}

static void
demo_menu_sheet_dispose (GObject *object)
{
  DemoMenuSheet *self = DEMO_MENU_SHEET (object);

  g_clear_object (&self->menu);
  g_clear_object (&self->actions);

  G_OBJECT_CLASS (demo_menu_sheet_parent_class)->dispose (object);
}

static void
demo_menu_sheet_class_init (DemoMenuSheetClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = demo_menu_sheet_dispose;
}

DemoMenuSheet *
demo_menu_sheet_new (void)
{
  return g_object_new (DEMO_TYPE_MENU_SHEET, NULL);
}
