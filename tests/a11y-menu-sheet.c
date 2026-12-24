/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielMenuSheet and assistive technology (docs/design/menu-sheet.md, "Accessibility"). */

#include <adwaita.h>
#include <priel.h>

#include "priel-menu-sheet-private.h"
#include "priel-test-log.h"

static GtkWidget *
row_at (GtkWidget *list, int index)
{
  return GTK_WIDGET (gtk_list_box_get_row_at_index (GTK_LIST_BOX (list), index));
}

static GtkWidget *
find_list (GtkWidget *widget)
{
  if (GTK_IS_LIST_BOX (widget) && gtk_widget_get_first_child (widget))
    return widget;
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c)) {
    GtkWidget *list = find_list (c);

    if (list)
      return list;
  }
  return NULL;
}

static void
check_name (GtkWidget *widget, const char *name)
{
  g_autofree char *error = gtk_test_accessible_check_property (GTK_ACCESSIBLE (widget), GTK_ACCESSIBLE_PROPERTY_LABEL, name);

  g_assert_cmpstr (error, ==, NULL);
}

static void
check_checked (GtkWidget *widget, GtkAccessibleTristate checked)
{
  g_autofree char *error = gtk_test_accessible_check_state (GTK_ACCESSIBLE (widget), GTK_ACCESSIBLE_STATE_CHECKED, checked);

  g_assert_cmpstr (error, ==, NULL);
}

static void
test_roles (void)
{
  g_autoptr (GMenu) menu = g_menu_new ();
  g_autoptr (GMenu) section = g_menu_new ();
  g_autoptr (GMenu) more = g_menu_new ();
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  g_autoptr (GSimpleAction) wrap = g_simple_action_new_stateful ("wrap", NULL, g_variant_new_boolean (TRUE));
  g_autoptr (GSimpleAction) sort = g_simple_action_new_stateful ("sort", G_VARIANT_TYPE_STRING, g_variant_new_string ("name"));
  g_autoptr (GSimpleAction) open = g_simple_action_new ("open", NULL);
  PrielMenuSheet *sheet;
  GtkWidget      *box, *list;

  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (wrap));
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (sort));
  g_action_map_add_action (G_ACTION_MAP (group), G_ACTION (open));
  g_menu_append (section, "Open", "doc.open");
  g_menu_append (section, "Wrap", "doc.wrap");
  g_menu_append (section, "Name", "doc.sort::name");
  g_menu_append (section, "Size", "doc.sort::size");
  g_menu_append_submenu (section, "More", G_MENU_MODEL (more));
  g_menu_append_section (menu, "V_iew & More", G_MENU_MODEL (section));

  sheet = PRIEL_MENU_SHEET (g_object_ref_sink (priel_menu_sheet_new (G_MENU_MODEL (menu))));
  priel_menu_sheet_add_action_group (sheet, "doc", G_ACTION_GROUP (group));
  box = priel_menu_sheet_get_menu_box (sheet);
  list = find_list (box);
  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (box), GTK_ACCESSIBLE_ROLE_MENU);
  check_name (box, "Menu");
  adw_dialog_set_title (ADW_DIALOG (sheet), "holiday.jpg");
  check_name (box, "holiday.jpg");
  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (list), GTK_ACCESSIBLE_ROLE_GROUP);
  check_name (list, "View & More");

  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (row_at (list, 0)), GTK_ACCESSIBLE_ROLE_MENU_ITEM);
  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (row_at (list, 1)), GTK_ACCESSIBLE_ROLE_MENU_ITEM_CHECKBOX);
  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (row_at (list, 2)), GTK_ACCESSIBLE_ROLE_MENU_ITEM_RADIO);
  check_checked (row_at (list, 1), GTK_ACCESSIBLE_TRISTATE_TRUE);
  check_checked (row_at (list, 2), GTK_ACCESSIBLE_TRISTATE_TRUE);
  check_checked (row_at (list, 3), GTK_ACCESSIBLE_TRISTATE_FALSE);
  g_simple_action_set_state (wrap, g_variant_new_boolean (FALSE));
  g_simple_action_set_state (sort, g_variant_new_string ("size"));
  check_checked (row_at (list, 1), GTK_ACCESSIBLE_TRISTATE_FALSE);
  check_checked (row_at (list, 2), GTK_ACCESSIBLE_TRISTATE_FALSE);
  check_checked (row_at (list, 3), GTK_ACCESSIBLE_TRISTATE_TRUE);
  gtk_test_accessible_assert_property (GTK_ACCESSIBLE (row_at (list, 4)), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, TRUE);
  g_object_unref (sheet);
}

int
main (int   argc,
      char *argv[])
{
  g_setenv ("GTK_A11Y", "test", TRUE);
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/a11y-menu-sheet/roles", test_roles);
  return g_test_run ();
}
