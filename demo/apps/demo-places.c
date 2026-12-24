/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-places.h"

#include <glib/gi18n.h>
#include <priel.h>

struct _DemoPlaces
{
  AdwNavigationPage parent_instance;

  PrielAdaptivePane *pane;
  GtkWidget         *search;
  GtkWidget         *scrolled;
  GtkWidget         *list;
  GtkWidget         *status;
};

G_DEFINE_FINAL_TYPE (DemoPlaces, demo_places, ADW_TYPE_NAVIGATION_PAGE)

static const char *places[] = { "Bergen", "Cuxhaven", "Dublin", "Esbjerg", "Hamburg", "Husum", "Lisboa", "Oostende", "Porto", "Rotterdam", "Tallinn", "Tromsø" };

void
demo_places_set_mouse_drag (DemoPlaces *self    G_GNUC_UNUSED,
                            gboolean mouse_drag G_GNUC_UNUSED)
{
}

static void
open_cb (DemoPlaces *self)
{
  priel_adaptive_pane_set_open (self->pane, TRUE);
}

static void
chosen_cb (DemoPlaces    *self,
           GtkListBoxRow *row)
{
  adw_status_page_set_title (ADW_STATUS_PAGE (self->status), adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row)));
  priel_adaptive_pane_set_open (self->pane, FALSE);
}

static gboolean
filter_cb (GtkListBoxRow *row,
           gpointer       data)
{
  DemoPlaces      *self = data;
  g_autofree char *wanted = g_utf8_casefold (gtk_editable_get_text (GTK_EDITABLE (self->search)), -1);
  g_autofree char *title = g_utf8_casefold (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row)), -1);

  return strstr (title, wanted) != NULL;
}

static GtkWidget *
create_content (DemoPlaces *self)
{
  GtkWidget *box = g_object_new (GTK_TYPE_BOX, "orientation", GTK_ORIENTATION_VERTICAL, "spacing", 12,
                                 "margin-start", 6, "margin-end", 6, "margin-top", 6, "margin-bottom", 6, NULL);
  GtkWidget *empty = gtk_label_new (_ ("No Results Found"));

  self->search = gtk_search_entry_new ();
  gtk_search_entry_set_placeholder_text (GTK_SEARCH_ENTRY (self->search), _ ("Search places"));
  gtk_box_append (GTK_BOX (box), self->search);

  self->list = gtk_list_box_new ();
  gtk_widget_add_css_class (self->list, "navigation-sidebar");
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (self->list), GTK_SELECTION_NONE);
  for (guint i = 0; i < G_N_ELEMENTS (places); i++)
    gtk_list_box_append (GTK_LIST_BOX (self->list),
                         g_object_new (ADW_TYPE_ACTION_ROW, "title", places[i], "activatable", TRUE, NULL));
  gtk_widget_add_css_class (empty, "dim-label");
  gtk_widget_set_margin_top (empty, 24);
  gtk_widget_set_margin_bottom (empty, 24);
  gtk_list_box_set_placeholder (GTK_LIST_BOX (self->list), empty);
  gtk_list_box_set_filter_func (GTK_LIST_BOX (self->list), filter_cb, self, NULL);
  g_signal_connect_swapped (self->list, "row-activated", G_CALLBACK (chosen_cb), self);
  g_signal_connect_swapped (self->search, "search-changed", G_CALLBACK (gtk_list_box_invalidate_filter), self->list);

  /* As high as the list, so that a sheet shows all of it if the window allows. */
  self->scrolled = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (self->scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (self->scrolled), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (self->scrolled), self->list);
  gtk_widget_set_size_request (self->scrolled, 280, -1);
  gtk_widget_set_vexpand (self->scrolled, TRUE);
  gtk_box_append (GTK_BOX (box), self->scrolled);
  return box;
}

static void
demo_places_init (DemoPlaces *self)
{
  GtkWidget     *toolbar = adw_toolbar_view_new ();
  GtkWidget     *header = adw_header_bar_new ();
  GtkWidget     *bin = adw_breakpoint_bin_new ();
  GtkWidget     *button = gtk_button_new_from_icon_name ("mark-location-symbolic");
  AdwBreakpoint *wide = adw_breakpoint_new (adw_breakpoint_condition_parse ("min-width: 600sp"));
  GValue         value = G_VALUE_INIT;

  adw_navigation_page_set_title (ADW_NAVIGATION_PAGE (self), _ ("Places"));
  adw_navigation_page_set_tag (ADW_NAVIGATION_PAGE (self), "places");

  gtk_widget_set_tooltip_text (button, _ ("Choose Place"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, TRUE, -1);
  g_signal_connect_swapped (button, "clicked", G_CALLBACK (open_cb), self);

  self->pane = PRIEL_ADAPTIVE_PANE (priel_adaptive_pane_new ());
  priel_adaptive_pane_set_child (self->pane, button);
  priel_adaptive_pane_set_title (self->pane, _ ("Places"));
  priel_adaptive_pane_set_content (self->pane, create_content (self));
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), GTK_WIDGET (self->pane));

  self->status = adw_status_page_new ();
  adw_status_page_set_icon_name (ADW_STATUS_PAGE (self->status), "weather-few-clouds-symbolic");
  adw_status_page_set_title (ADW_STATUS_PAGE (self->status), places[4]);
  adw_status_page_set_description (ADW_STATUS_PAGE (self->status), _ ("Open the places at the top, type something, then make the window wider"));

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), self->status);

  g_value_init (&value, PRIEL_TYPE_ADAPTIVE_PANE_PRESENTATION);
  g_value_set_enum (&value, PRIEL_ADAPTIVE_PANE_PRESENTATION_POPOVER);
  adw_breakpoint_add_setter (wide, G_OBJECT (self->pane), "presentation", &value);
  g_value_unset (&value);

  /* A popover stays the same size while a person searches. */
  g_value_init (&value, G_TYPE_INT);
  g_value_set_int (&value, 320);
  adw_breakpoint_add_setter (wide, G_OBJECT (self->scrolled), "min-content-height", &value);
  adw_breakpoint_add_setter (wide, G_OBJECT (self->scrolled), "max-content-height", &value);
  g_value_unset (&value);

  /* A phone begins with the list, or its keyboard would cover it. Beside a real keyboard the search is
   * what a person wants first. */
  priel_adaptive_pane_set_initial_focus (self->pane, GTK_WIDGET (gtk_list_box_get_row_at_index (GTK_LIST_BOX (self->list), 0)));
  g_value_init (&value, GTK_TYPE_WIDGET);
  g_value_set_object (&value, self->search);
  adw_breakpoint_add_setter (wide, G_OBJECT (self->pane), "initial-focus", &value);
  g_value_unset (&value);
  gtk_widget_set_size_request (bin, 360, 294);
  adw_breakpoint_bin_set_child (ADW_BREAKPOINT_BIN (bin), toolbar);
  adw_breakpoint_bin_add_breakpoint (ADW_BREAKPOINT_BIN (bin), wide);
  adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), bin);
}

static void
demo_places_class_init (DemoPlacesClass *klass G_GNUC_UNUSED)
{
}

DemoPlaces *
demo_places_new (void)
{
  return g_object_new (DEMO_TYPE_PLACES, NULL);
}
