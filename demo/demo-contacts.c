/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-contacts.h"

#include <glib/gi18n.h>
#include <priel.h>

#include "demo-contact.h"
#include "demo-context-sheet.h"
#include "demo-index-strip.h"
#include "demo-large-title.h"
#include "demo-swipe-registry.h"
#include "priel-pinned-header-private.h"
#include "priel-scroll-view-private.h"

typedef enum {
  KIND_ALL,
  KIND_FAVOURITES,
  KIND_RECENT,
} Kind;

typedef struct
{
  GListStore  *store;
  DemoContact *contact;
  guint        position;
} Deleted;

struct _DemoContacts
{
  AdwNavigationPage parent_instance;

  gboolean mouse_drag;

  GListStore         *store;
  GListStore         *recent;
  GtkStringFilter    *search_filter;
  GtkMultiSelection  *selection;
  GtkFilterListModel *favourites;

  AdwToastOverlay *overlay;
  GtkWidget       *search_bar;
  GtkWidget       *search_button;
  GtkWidget       *title_stack;
  GtkWidget       *count;
  GtkWidget       *cancel_button;
  GtkWidget       *delete_button;
  AdwViewStack    *stack;
  GtkWidget       *pager;

  GtkWidget      *lists[3];
  GtkWidget      *bins[3];
  GtkWidget      *scrollers[3];
  GtkWidget      *pinned;
  GtkWidget      *all_overlay;
  GtkWidget      *index_strip;
  GtkWidget      *header;
  GtkWidget      *window_title;
  DemoLargeTitle *large_title;
  GtkWidget      *refresh_view;
  guint           refresh_timeout;
  guint           n_refreshes;
  guint           n_calls;

  PrielSelectionGesture *gesture;

  GArray   *deleted;
  AdwToast *undo_toast;
};

G_DEFINE_FINAL_TYPE (DemoContacts, demo_contacts, ADW_TYPE_NAVIGATION_PAGE)

/* ---- the scroller ---- */

static GtkWidget *
scroller_new (gboolean mouse_drag)
{
  GtkWidget *scroller;

  scroller = g_object_ref_sink (priel_scroll_view_new ());
  priel_scroll_view_set_hscrollbar_policy (PRIEL_SCROLL_VIEW (scroller), GTK_POLICY_NEVER);
  priel_scroll_view_set_vscrollbar_policy (PRIEL_SCROLL_VIEW (scroller), GTK_POLICY_AUTOMATIC);
  priel_scroll_view_set_allow_mouse_drag (PRIEL_SCROLL_VIEW (scroller), mouse_drag);
  gtk_widget_set_vexpand (scroller, TRUE);

  return scroller;
}

static void
scroller_set_child (GtkWidget *scroller,
                    GtkWidget *child)
{
  priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (scroller), child);
}

static GtkAdjustment *
scroller_vadjustment (GtkWidget *scroller)
{
  return priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (scroller));
}

/* ---- toasts, delete and undo ---- */

static void
toast (DemoContacts *self,
       const char   *text)
{
  adw_toast_overlay_add_toast (self->overlay, adw_toast_new (text));
}

static void
deleted_clear (gpointer data)
{
  Deleted *deleted = data;

  g_clear_object (&deleted->store);
  g_clear_object (&deleted->contact);
}

static void
toast_dismissed_cb (AdwToast *toast G_GNUC_UNUSED,
                    DemoContacts   *self)
{
  GAction *undo = g_action_map_lookup_action (G_ACTION_MAP (g_object_get_data (G_OBJECT (self), "actions")), "undo");

  self->undo_toast = NULL;
  g_array_set_size (self->deleted, 0);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (undo), FALSE);
}

static void
update_undo_toast (DemoContacts *self)
{
  guint            n = self->deleted->len;
  g_autofree char *title = NULL;

  if (n == 1) {
    Deleted *deleted = &g_array_index (self->deleted, Deleted, 0);

    title = g_markup_printf_escaped (_ ("‘%s’ deleted"), demo_contact_get_name (deleted->contact));
  } else {
    title = g_strdup_printf (ngettext ("%d contact deleted", "%d contacts deleted", n), n);
  }

  if (!self->undo_toast) {
    GAction *undo = g_action_map_lookup_action (G_ACTION_MAP (g_object_get_data (G_OBJECT (self), "actions")), "undo");

    self->undo_toast = adw_toast_new (title);
    adw_toast_set_use_markup (self->undo_toast, TRUE);
    adw_toast_set_button_label (self->undo_toast, _ ("_Undo"));
    adw_toast_set_action_name (self->undo_toast, "contacts.undo");
    adw_toast_set_priority (self->undo_toast, ADW_TOAST_PRIORITY_HIGH);
    g_signal_connect (self->undo_toast, "dismissed", G_CALLBACK (toast_dismissed_cb), self);
    g_simple_action_set_enabled (G_SIMPLE_ACTION (undo), TRUE);
    adw_toast_overlay_add_toast (self->overlay, self->undo_toast);
  } else {
    adw_toast_set_use_markup (self->undo_toast, n == 1);
    adw_toast_set_title (self->undo_toast, title);
  }
}

static void
delete_contact (DemoContacts *self,
                Kind          kind,
                DemoContact  *contact)
{
  GListStore *store = kind == KIND_RECENT ? self->recent : self->store;
  Deleted     deleted;

  if (!g_list_store_find (store, contact, &deleted.position))
    return;
  deleted.store = g_object_ref (store);
  deleted.contact = g_object_ref (contact);
  g_array_append_val (self->deleted, deleted);
  g_list_store_remove (store, deleted.position);
  update_undo_toast (self);
}

static void
undo_cb (GSimpleAction *action G_GNUC_UNUSED,
         GVariant *parameter   G_GNUC_UNUSED,
         gpointer              data)
{
  DemoContacts *self = data;
  AdwToast     *undo_toast = self->undo_toast;

  if (!undo_toast)
    return;
  for (guint i = self->deleted->len; i > 0; i--) {
    Deleted *deleted = &g_array_index (self->deleted, Deleted, i - 1);

    g_list_store_insert (deleted->store, MIN (deleted->position, g_list_model_get_n_items (G_LIST_MODEL (deleted->store))),
                         deleted->contact);
  }
  g_array_set_size (self->deleted, 0);
  adw_toast_dismiss (undo_toast);
}

static void
toast_cb (GSimpleAction *action G_GNUC_UNUSED,
          GVariant             *parameter,
          gpointer              data)
{
  toast (data, g_variant_get_string (parameter, NULL));
}

/* ---- the detail page ---- */

static void
detail_call_cb (GtkButton *button G_GNUC_UNUSED,
                AdwToastOverlay  *overlay)
{
  DemoContact     *contact = g_object_get_data (G_OBJECT (overlay), "contact");
  g_autofree char *text = g_strdup_printf (_ ("Calling %s…"), demo_contact_get_name (contact));

  adw_toast_overlay_add_toast (overlay, adw_toast_new (text));
}

static void
detail_message_cb (GtkButton *button G_GNUC_UNUSED,
                   AdwToastOverlay  *overlay)
{
  DemoContact     *contact = g_object_get_data (G_OBJECT (overlay), "contact");
  g_autofree char *text = g_strdup_printf (_ ("Writing to %s…"), demo_contact_get_name (contact));

  adw_toast_overlay_add_toast (overlay, adw_toast_new (text));
}

static void
favourite_label_update (DemoContact      *contact,
                        GParamSpec *pspec G_GNUC_UNUSED,
                        GtkWidget        *content)
{
  gboolean favourite = demo_contact_get_favourite (contact);

  adw_button_content_set_icon_name (ADW_BUTTON_CONTENT (content), favourite ? "starred-symbolic" : "non-starred-symbolic");
  adw_button_content_set_label (ADW_BUTTON_CONTENT (content), favourite ? _ ("Favourite") : _ ("Add to Favourites"));
}

static void
detail_favourite_cb (GtkButton *button G_GNUC_UNUSED,
                     DemoContact      *contact)
{
  demo_contact_set_favourite (contact, !demo_contact_get_favourite (contact));
}

static GtkWidget *
detail_button (const char *icon,
               const char *label)
{
  GtkWidget *button = gtk_button_new ();
  GtkWidget *content = adw_button_content_new ();

  adw_button_content_set_icon_name (ADW_BUTTON_CONTENT (content), icon);
  adw_button_content_set_label (ADW_BUTTON_CONTENT (content), label);
  gtk_button_set_child (GTK_BUTTON (button), content);
  gtk_widget_add_css_class (button, "pill");

  return button;
}

static GtkWidget *
detail_page_new (DemoContact *contact)
{
  GtkWidget *toolbar, *header, *overlay, *clamp, *box, *avatar, *name, *number, *buttons, *call, *message, *favourite,
      *favourite_content;
  GtkWidget *page;

  toolbar = adw_toolbar_view_new ();
  gtk_widget_add_css_class (toolbar, "view");
  header = adw_header_bar_new ();
  adw_header_bar_set_title_widget (ADW_HEADER_BAR (header), adw_window_title_new ("", ""));
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);

  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_top (box, 24);
  gtk_widget_set_margin_bottom (box, 24);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);

  avatar = adw_avatar_new (96, demo_contact_get_name (contact), TRUE);
  gtk_widget_set_halign (avatar, GTK_ALIGN_CENTER);
  name = gtk_label_new (demo_contact_get_name (contact));
  gtk_widget_add_css_class (name, "title-1");
  gtk_label_set_wrap (GTK_LABEL (name), TRUE);
  gtk_label_set_justify (GTK_LABEL (name), GTK_JUSTIFY_CENTER);
  number = gtk_label_new (demo_contact_get_number (contact));
  gtk_widget_add_css_class (number, "dimmed");
  gtk_widget_add_css_class (number, "numeric");

  overlay = adw_toast_overlay_new ();
  g_object_set_data_full (G_OBJECT (overlay), "contact", g_object_ref (contact), g_object_unref);

  buttons = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_top (buttons, 12);
  gtk_widget_set_halign (buttons, GTK_ALIGN_CENTER);
  call = detail_button ("call-start-symbolic", _ ("Call"));
  gtk_widget_add_css_class (call, "suggested-action");
  message = detail_button ("mail-send-symbolic", _ ("Message"));
  favourite_content = adw_button_content_new ();
  favourite = gtk_button_new ();
  gtk_button_set_child (GTK_BUTTON (favourite), favourite_content);
  gtk_widget_add_css_class (favourite, "pill");
  favourite_label_update (contact, NULL, favourite_content);
  g_signal_connect_object (contact, "notify::favourite", G_CALLBACK (favourite_label_update), favourite_content, 0);
  g_signal_connect (call, "clicked", G_CALLBACK (detail_call_cb), overlay);
  g_signal_connect (message, "clicked", G_CALLBACK (detail_message_cb), overlay);
  g_signal_connect_object (favourite, "clicked", G_CALLBACK (detail_favourite_cb), contact, 0);
  gtk_box_append (GTK_BOX (buttons), call);
  gtk_box_append (GTK_BOX (buttons), message);
  gtk_box_append (GTK_BOX (buttons), favourite);

  gtk_box_append (GTK_BOX (box), avatar);
  gtk_box_append (GTK_BOX (box), name);
  gtk_box_append (GTK_BOX (box), number);
  gtk_box_append (GTK_BOX (box), buttons);

  clamp = adw_clamp_new ();
  adw_clamp_set_child (ADW_CLAMP (clamp), box);
  adw_toast_overlay_set_child (ADW_TOAST_OVERLAY (overlay), clamp);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), overlay);

  page = GTK_WIDGET (adw_navigation_page_new (toolbar, demo_contact_get_name (contact)));
  adw_navigation_page_set_tag (ADW_NAVIGATION_PAGE (page), "detail");

  return page;
}

static void
open_detail (DemoContacts *self,
             DemoContact  *contact)
{
  AdwNavigationView *nav = ADW_NAVIGATION_VIEW (gtk_widget_get_ancestor (GTK_WIDGET (self), ADW_TYPE_NAVIGATION_VIEW));

  if (nav && contact)
    adw_navigation_view_push (nav, ADW_NAVIGATION_PAGE (detail_page_new (contact)));
}

static void
list_activate_cb (GtkListView  *list,
                  guint         position,
                  DemoContacts *self)
{
  g_autoptr (DemoContact) contact = g_list_model_get_item (G_LIST_MODEL (gtk_list_view_get_model (list)), position);

  open_detail (self, contact);
}

/* ---- selection mode ---- */

static void
update_selection (DemoContacts *self)
{
  gboolean         active = priel_selection_gesture_get_active (self->gesture);
  guint            n = priel_selection_gesture_get_n_selected (self->gesture);
  g_autofree char *text = g_strdup_printf (ngettext ("%d selected", "%d selected", n), n);

  gtk_stack_set_visible_child_name (GTK_STACK (self->title_stack), active ? "count" : "title");
  gtk_label_set_label (GTK_LABEL (self->count), n ? text : _ ("Select Contacts"));
  gtk_widget_set_visible (self->cancel_button, active);
  gtk_widget_set_visible (self->delete_button, active);
  gtk_widget_set_sensitive (self->delete_button, n > 0);
  gtk_widget_set_visible (self->search_button, !active);
  if (active)
    gtk_search_bar_set_search_mode (GTK_SEARCH_BAR (self->search_bar), FALSE);
}

static void
cancel_selection_cb (GtkButton *button G_GNUC_UNUSED,
                     DemoContacts     *self)
{
  priel_selection_gesture_set_active (self->gesture, FALSE);
}

static void
delete_selection_cb (GtkButton *button G_GNUC_UNUSED,
                     DemoContacts     *self)
{
  GtkSelectionModel *model = GTK_SELECTION_MODEL (self->selection);
  g_autoptr (GtkBitset) selected = gtk_selection_model_get_selection (model);
  g_autoptr (GPtrArray) picked = g_ptr_array_new_with_free_func (g_object_unref);
  GtkBitsetIter iter;
  guint         position;

  for (gboolean ok = gtk_bitset_iter_init_first (&iter, selected, &position); ok;
       ok = gtk_bitset_iter_next (&iter, &position))
    g_ptr_array_add (picked, g_list_model_get_item (G_LIST_MODEL (model), position));
  priel_selection_gesture_set_active (self->gesture, FALSE);
  for (guint i = 0; i < picked->len; i++)
    delete_contact (self, KIND_ALL, g_ptr_array_index (picked, i));
}

guint
demo_contacts_get_n_refreshes (DemoContacts *self)
{
  return self->n_refreshes;
}

void
demo_contacts_select_row (DemoContacts *self,
                          guint         position)
{
  priel_selection_gesture_set_active (self->gesture, TRUE);
  gtk_selection_model_select_item (GTK_SELECTION_MODEL (self->selection), position, FALSE);
}

/* ---- the rows ---- */

typedef struct
{
  Kind kind;
} Config;

static DemoContact *
row_contact (GtkWidget *row)
{
  return g_object_get_data (G_OBJECT (row), "contact");
}

static DemoContacts *
row_page (GtkWidget *row)
{
  return DEMO_CONTACTS (gtk_widget_get_ancestor (row, DEMO_TYPE_CONTACTS));
}

static Kind
row_kind (GtkWidget *row)
{
  return GPOINTER_TO_INT (g_object_get_data (G_OBJECT (row), "kind"));
}

static void
call_contact (DemoContacts *self,
              DemoContact  *contact)
{
  g_autofree char *text = g_strdup_printf (_ ("Calling %s…"), demo_contact_get_name (contact));

  self->n_calls++;
  toast (self, text);
}

static void
call_cb (GSimpleAction *action G_GNUC_UNUSED,
         GVariant *parameter   G_GNUC_UNUSED,
         gpointer              row)
{
  DemoContact *contact = row_contact (row);

  if (contact)
    call_contact (row_page (row), contact);
}

static void
message_cb (GSimpleAction *action G_GNUC_UNUSED,
            GVariant *parameter   G_GNUC_UNUSED,
            gpointer              row)
{
  DemoContact *contact = row_contact (row);

  if (contact) {
    g_autofree char *text = g_strdup_printf (_ ("Writing to %s…"), demo_contact_get_name (contact));

    toast (row_page (row), text);
  }
}

static void
favourite_cb (GSimpleAction *action G_GNUC_UNUSED,
              GVariant *parameter   G_GNUC_UNUSED,
              gpointer              row)
{
  DemoContact *contact = row_contact (row);

  if (contact)
    demo_contact_set_favourite (contact, !demo_contact_get_favourite (contact));
}

static void
delete_row_cb (GSimpleAction *action G_GNUC_UNUSED,
               GVariant *parameter   G_GNUC_UNUSED,
               gpointer              row)
{
  DemoContact *contact = row_contact (row);

  if (contact)
    delete_contact (row_page (row), row_kind (row), contact);
}

/* The swipe actions name their contact instead of asking the row: the index strip can hand the row to
 * another contact before a committed swipe has settled. The names are all different. */
static void
swiped_cb (GSimpleAction *action,
           GVariant      *name,
           gpointer       data)
{
  DemoContacts *self = data;
  GListModel   *model = G_LIST_MODEL (self->store);

  for (guint i = 0; i < g_list_model_get_n_items (model); i++) {
    g_autoptr (DemoContact) contact = g_list_model_get_item (model, i);

    if (!g_str_equal (demo_contact_get_name (contact), g_variant_get_string (name, NULL)))
      continue;
    if (g_str_equal (g_action_get_name (G_ACTION (action)), "delete"))
      delete_contact (self, KIND_ALL, contact);
    else
      call_contact (self, contact);
    return;
  }
}

static void
select_cb (GSimpleAction *action G_GNUC_UNUSED,
           GVariant *parameter   G_GNUC_UNUSED,
           gpointer              row)
{
  DemoContact  *contact = row_contact (row);
  DemoContacts *self = row_page (row);
  GListModel   *model = G_LIST_MODEL (self->selection);

  for (guint i = 0; contact && i < g_list_model_get_n_items (model); i++) {
    g_autoptr (DemoContact) item = g_list_model_get_item (model, i);

    if (item == contact) {
      demo_contacts_select_row (self, i);
      return;
    }
  }
}

static GMenu *
build_menu (Kind     kind,
            gboolean favourite)
{
  GMenu *menu = g_menu_new ();
  GMenu *first = g_menu_new ();
  GMenu *second = g_menu_new ();

  g_menu_append (first, _ ("_Call"), "row.call");
  g_menu_append (first, _ ("_Message"), "row.message");
  g_menu_append (first, favourite ? _ ("Remove from _Favourites") : _ ("Add to _Favourites"), "row.favourite");
  if (kind == KIND_ALL)
    g_menu_append (second, _ ("_Select"), "row.select");
  g_menu_append (second, _ ("_Delete"), "row.delete");
  g_menu_append_section (menu, NULL, G_MENU_MODEL (first));
  g_menu_append_section (menu, NULL, G_MENU_MODEL (second));
  g_object_unref (first);
  g_object_unref (second);

  return menu;
}

static void
setup_menu_cb (PrielContextBin *bin)
{
  DemoContact *contact = row_contact (GTK_WIDGET (bin));
  g_autoptr (GMenu) menu = NULL;

  if (!contact)
    return;
  menu = build_menu (row_kind (GTK_WIDGET (bin)), demo_contact_get_favourite (contact));
  priel_context_bin_set_menu_model (bin, G_MENU_MODEL (menu));
  priel_context_bin_set_sheet_title (bin, demo_contact_get_name (contact));
}

/* The widgets of a row, by what they show. Only the rows of "All" have the swipe and the menu:
 * the other two lists give the pager the whole page. */
static GtkWidget *
row_box (GtkWidget *outer)
{
  GtkWidget *content = outer;

  if (PRIEL_IS_CONTEXT_BIN (outer))
    content = priel_swipe_bin_get_child (PRIEL_SWIPE_BIN (priel_context_bin_get_child (PRIEL_CONTEXT_BIN (outer))));

  return GTK_IS_GRID (content) ? gtk_grid_get_child_at (GTK_GRID (content), 1, 0) : content;
}

static GtkWidget *
new_label (const char *classes[])
{
  GtkWidget *label = gtk_label_new (NULL);

  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  if (classes)
    gtk_widget_set_css_classes (label, classes);

  return label;
}

static void
setup_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
          GtkListItem                      *item,
          gpointer                          data)
{
  static const GActionEntry entries[] = {
    { .name = "call", .activate = call_cb },
    { .name = "message", .activate = message_cb },
    { .name = "favourite", .activate = favourite_cb },
    { .name = "select", .activate = select_cb },
    { .name = "delete", .activate = delete_row_cb },
  };
  static const char *dimmed[] = { "caption", "dimmed", "numeric", NULL };
  const Config      *config = data;
  g_autoptr (PrielSwipeAction) start = g_object_new (PRIEL_TYPE_SWIPE_ACTION,
                                                     "title", _ ("_Call"),
                                                     "icon-name", "call-start-symbolic",
                                                     "requires-distance", TRUE,
                                                     "action-name", "contacts.call",
                                                     "role", PRIEL_SWIPE_ROLE_SUCCESS, NULL);
  g_autoptr (PrielSwipeAction) end = g_object_new (PRIEL_TYPE_SWIPE_ACTION,
                                                   "title", _ ("_Delete"),
                                                   "icon-name", "user-trash-symbolic",
                                                   "action-name", "contacts.delete",
                                                   "role", PRIEL_SWIPE_ROLE_DESTRUCTIVE,
                                                   "dismisses", TRUE, NULL);
  g_autoptr (GMenu) menu = build_menu (config->kind, FALSE);
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  GtkWidget *box, *avatar, *column, *name, *number, *time, *content, *swipe, *outer;

  box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  avatar = adw_avatar_new (40, NULL, TRUE);
  gtk_widget_set_valign (avatar, GTK_ALIGN_CENTER);
  column = gtk_box_new (GTK_ORIENTATION_VERTICAL, 3);
  gtk_widget_set_hexpand (column, TRUE);
  gtk_widget_set_valign (column, GTK_ALIGN_CENTER);
  name = new_label (NULL);
  number = new_label (dimmed);
  time = new_label (dimmed);
  gtk_label_set_xalign (GTK_LABEL (time), 1);
  gtk_widget_set_valign (time, GTK_ALIGN_CENTER);
  gtk_widget_set_visible (time, config->kind == KIND_RECENT);
  gtk_box_append (GTK_BOX (column), name);
  gtk_box_append (GTK_BOX (column), number);
  gtk_box_append (GTK_BOX (box), avatar);
  gtk_box_append (GTK_BOX (box), column);
  gtk_box_append (GTK_BOX (box), time);
  g_object_set_data (G_OBJECT (box), "avatar", avatar);
  g_object_set_data (G_OBJECT (box), "name", name);
  g_object_set_data (G_OBJECT (box), "number", number);
  g_object_set_data (G_OBJECT (box), "time", time);
  gtk_widget_add_css_class (box, "contact");
  gtk_widget_set_margin_top (box, 6);
  gtk_widget_set_margin_bottom (box, 6);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);

  if (config->kind == KIND_ALL) {
    content = gtk_grid_new ();
    gtk_grid_attach (GTK_GRID (content), priel_selection_check_new (), 0, 0, 1, 1);
    gtk_widget_set_hexpand (box, TRUE);
    gtk_grid_attach (GTK_GRID (content), box, 1, 0, 1, 1);
  } else {
    content = box;
  }

  if (config->kind == KIND_ALL) {
    swipe = g_object_new (PRIEL_TYPE_SWIPE_BIN, "start-action", start, "end-action", end, NULL);
    demo_swipe_registry_add (swipe);
    priel_swipe_bin_set_child (PRIEL_SWIPE_BIN (swipe), content);
    outer = priel_context_bin_new ();
    priel_context_bin_set_child (PRIEL_CONTEXT_BIN (outer), swipe);
    priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (outer), G_MENU_MODEL (menu));
    g_signal_connect (outer, "setup-menu", G_CALLBACK (setup_menu_cb), NULL);
    g_object_set_data (G_OBJECT (outer), "kind", GINT_TO_POINTER (config->kind));
    g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), outer);
    priel_context_bin_add_action_group (PRIEL_CONTEXT_BIN (outer), "row", G_ACTION_GROUP (group));
    demo_context_sheet_follow_window (PRIEL_CONTEXT_BIN (outer));
  } else {
    outer = content;
  }

  gtk_list_item_set_child (item, outer);
  gtk_list_item_set_activatable (item, TRUE);
  gtk_list_item_set_selectable (item, config->kind == KIND_ALL);
}

static void
bind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
         GtkListItem                      *item,
         gpointer user_data                G_GNUC_UNUSED)
{
  DemoContact     *contact = DEMO_CONTACT (gtk_list_item_get_item (item));
  GtkWidget       *outer = gtk_list_item_get_child (item);
  GtkWidget       *box = row_box (outer);
  g_autofree char *label = g_strdup_printf ("%s, %s", demo_contact_get_name (contact), demo_contact_get_number (contact));

  adw_avatar_set_text (ADW_AVATAR (g_object_get_data (G_OBJECT (box), "avatar")), demo_contact_get_name (contact));
  gtk_label_set_text (GTK_LABEL (g_object_get_data (G_OBJECT (box), "name")), demo_contact_get_name (contact));
  gtk_label_set_text (GTK_LABEL (g_object_get_data (G_OBJECT (box), "number")), demo_contact_get_number (contact));
  gtk_label_set_text (GTK_LABEL (g_object_get_data (G_OBJECT (box), "time")), demo_contact_get_time (contact));
  gtk_list_item_set_accessible_label (item, label);
  g_object_set_data (G_OBJECT (outer), "contact", contact);
  if (PRIEL_IS_CONTEXT_BIN (outer)) {
    PrielSwipeBin *swipe = PRIEL_SWIPE_BIN (priel_context_bin_get_child (PRIEL_CONTEXT_BIN (outer)));

    priel_swipe_action_set_action_target (priel_swipe_bin_get_start_action (swipe), "s", demo_contact_get_name (contact));
    priel_swipe_action_set_action_target (priel_swipe_bin_get_end_action (swipe), "s", demo_contact_get_name (contact));
  }
}

static void
unbind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
           GtkListItem                      *item,
           gpointer user_data                G_GNUC_UNUSED)
{
  g_object_set_data (G_OBJECT (gtk_list_item_get_child (item)), "contact", NULL);
}

static void
config_free (gpointer data, GClosure *closure G_GNUC_UNUSED)
{
  g_free (data);
}

static void
header_setup_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
                 GtkListHeader                    *header,
                 gpointer user_data                G_GNUC_UNUSED)
{
  GtkWidget *button = gtk_button_new_with_label ("");

  /* The letter opens the sheet with all of them. Its text stands where the rows' does. */
  gtk_widget_set_halign (button, GTK_ALIGN_START);
  gtk_widget_add_css_class (button, "flat");
  gtk_widget_add_css_class (button, "section");
  gtk_widget_set_tooltip_text (button, _ ("Jump to Another Letter"));
  gtk_actionable_set_action_name (GTK_ACTIONABLE (button), "contacts.jump");
  gtk_list_header_set_child (header, demo_large_title_header_new (_ ("Contacts"), button));
}

static void
header_bind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
                GtkListHeader                    *header,
                DemoContacts                     *self)
{
  DemoContact *contact = DEMO_CONTACT (gtk_list_header_get_item (header));
  GtkWidget   *box = gtk_list_header_get_child (header);

  gtk_button_set_label (GTK_BUTTON (g_object_get_data (G_OBJECT (box), "heading")), demo_contact_get_initial (contact));
  demo_large_title_header_bind (self->large_title, header);
}

static void
header_unbind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
                  GtkListHeader                    *header,
                  DemoContacts                     *self)
{
  demo_large_title_header_unbind (self->large_title, header);
}

static GtkWidget *
list_new (DemoContacts *self,
          GListModel   *model,
          Kind          kind)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  Config             *config = g_new0 (Config, 1);
  GtkSelectionModel  *selection = kind == KIND_ALL ? GTK_SELECTION_MODEL (g_object_ref (model)) : GTK_SELECTION_MODEL (gtk_no_selection_new (g_object_ref (model)));
  GtkWidget          *list;

  config->kind = kind;
  g_signal_connect_data (factory, "setup", G_CALLBACK (setup_cb), config, config_free, 0);
  g_signal_connect (factory, "bind", G_CALLBACK (bind_cb), NULL);
  g_signal_connect (factory, "unbind", G_CALLBACK (unbind_cb), NULL);
  list = gtk_list_view_new (selection, factory);
  gtk_list_view_set_single_click_activate (GTK_LIST_VIEW (list), TRUE);
  gtk_widget_add_css_class (list, "contact-list");
  g_signal_connect (list, "activate", G_CALLBACK (list_activate_cb), self);

  if (kind == KIND_ALL) {
    GtkListItemFactory *headers = gtk_signal_list_item_factory_new ();

    g_signal_connect (headers, "setup", G_CALLBACK (header_setup_cb), NULL);
    g_signal_connect (headers, "bind", G_CALLBACK (header_bind_cb), self);
    g_signal_connect (headers, "unbind", G_CALLBACK (header_unbind_cb), self);
    gtk_list_view_set_header_factory (GTK_LIST_VIEW (list), headers);
    g_object_unref (headers);
  }

  return list;
}

/* ---- the pages ---- */

static void
refresh_requested_cb (DemoContacts *self);

static gboolean
refresh_done_cb (gpointer data)
{
  DemoContacts *self = data;

  self->refresh_timeout = 0;
  priel_refresh_view_set_refreshing (PRIEL_REFRESH_VIEW (self->refresh_view), FALSE);

  return G_SOURCE_REMOVE;
}

/* The wait is a time the person waits for, so reduced motion does not shorten it. Nothing is
 * reshuffled: a contact list has no news to bring. */
static void
refresh_requested_cb (DemoContacts *self)
{
  if (self->refresh_timeout)
    return;
  self->n_refreshes++;
  self->refresh_timeout = g_timeout_add (1200, refresh_done_cb, self);
}

static void
refreshing_changed_cb (DemoContacts *self)
{
  if (priel_refresh_view_get_refreshing (PRIEL_REFRESH_VIEW (self->refresh_view)))
    refresh_requested_cb (self);
}

static void
build_pages (DemoContacts *self)
{
  for (guint i = 0; i < 3; i++) {
    if (self->scrollers[i]) {
      scroller_set_child (self->scrollers[i], NULL);
      g_clear_object (&self->scrollers[i]);
    }
  }
  priel_refresh_view_set_child (PRIEL_REFRESH_VIEW (self->refresh_view), NULL);
  gtk_overlay_set_child (GTK_OVERLAY (self->all_overlay), NULL);
  for (guint i = 0; i < 3; i++)
    adw_bin_set_child (ADW_BIN (self->bins[i]), NULL);

  for (guint i = 0; i < 3; i++)
    self->scrollers[i] = scroller_new (self->mouse_drag);
  scroller_set_child (self->scrollers[KIND_ALL], self->pinned);
  scroller_set_child (self->scrollers[KIND_FAVOURITES], self->lists[KIND_FAVOURITES]);
  scroller_set_child (self->scrollers[KIND_RECENT], self->lists[KIND_RECENT]);

  priel_refresh_view_set_child (PRIEL_REFRESH_VIEW (self->refresh_view), self->scrollers[KIND_ALL]);
  gtk_overlay_set_child (GTK_OVERLAY (self->all_overlay), self->refresh_view);
  adw_bin_set_child (ADW_BIN (self->bins[KIND_ALL]), self->all_overlay);
  demo_large_title_set_scroller (self->large_title, self->scrollers[KIND_ALL]);
  adw_bin_set_child (ADW_BIN (self->bins[KIND_FAVOURITES]), self->scrollers[KIND_FAVOURITES]);
  adw_bin_set_child (ADW_BIN (self->bins[KIND_RECENT]), self->scrollers[KIND_RECENT]);
}

void
demo_contacts_set_mouse_drag (DemoContacts *self,
                              gboolean      mouse_drag)
{
  if (self->scrollers[0] && self->mouse_drag == mouse_drag)
    return;
  self->mouse_drag = mouse_drag;
  priel_refresh_view_set_allow_mouse_drag (PRIEL_REFRESH_VIEW (self->refresh_view), mouse_drag);
  priel_view_pager_set_allow_mouse_drag (PRIEL_VIEW_PAGER (self->pager), mouse_drag);
  build_pages (self);
}

/* ---- the index strip ---- */

/* The first position of the section with this initial, or -1. */
static int
section_position (DemoContacts *self,
                  const char   *letter)
{
  GtkSectionModel *model = GTK_SECTION_MODEL (self->selection);
  guint            n = g_list_model_get_n_items (G_LIST_MODEL (model));

  for (guint pos = 0, start, end; pos < n; pos = end) {
    g_autoptr (DemoContact) contact = NULL;

    gtk_section_model_get_section (model, pos, &start, &end);
    contact = g_list_model_get_item (G_LIST_MODEL (model), start);
    if (g_strcmp0 (demo_contact_get_initial (contact), letter) == 0)
      return (int) start;
  }

  return -1;
}

static void
letters_update (DemoContacts *self)
{
  GtkSectionModel *model = GTK_SECTION_MODEL (self->selection);
  guint            n = g_list_model_get_n_items (G_LIST_MODEL (model));
  g_autoptr (GPtrArray) letters = g_ptr_array_new_with_free_func (g_free);

  for (guint pos = 0, start, end; pos < n; pos = end) {
    g_autoptr (DemoContact) contact = NULL;

    gtk_section_model_get_section (model, pos, &start, &end);
    contact = g_list_model_get_item (G_LIST_MODEL (model), start);
    g_ptr_array_add (letters, g_strdup (demo_contact_get_initial (contact)));
  }
  g_ptr_array_add (letters, NULL);
  demo_index_strip_set_letters (DEMO_INDEX_STRIP (self->index_strip), (const char *const *) letters->pdata);
}

static void
letter_changed_cb (DemoIndexStrip *strip G_GNUC_UNUSED,
                   const char           *letter,
                   DemoContacts         *self)
{
  int position = section_position (self, letter);

  if (position < 0)
    return;
  priel_scroll_view_stop (PRIEL_SCROLL_VIEW (self->scrollers[KIND_ALL]));
  priel_pinned_header_scroll_to_section (PRIEL_PINNED_HEADER (self->pinned), (guint) position);
}

static void
jump_cb (GSimpleAction *action G_GNUC_UNUSED,
         GVariant *parameter   G_GNUC_UNUSED,
         gpointer              data)
{
  DemoContacts  *self = data;
  GtkExpression *letter = gtk_property_expression_new (DEMO_TYPE_CONTACT, NULL, "initial");

  adw_view_stack_set_visible_child_name (self->stack, "all");
  adw_dialog_present (priel_section_sheet_new (PRIEL_PINNED_HEADER (self->pinned), letter), GTK_WIDGET (self));
}

static void
visible_page_cb (DemoContacts *self)
{
  demo_large_title_set_enabled (self->large_title,
                                g_strcmp0 (adw_view_stack_get_visible_child_name (self->stack), "all") == 0);
}

static void
search_changed_cb (GtkSearchEntry *entry,
                   DemoContacts   *self)
{
  gtk_string_filter_set_search (self->search_filter, gtk_editable_get_text (GTK_EDITABLE (entry)));
}

static void
add_page (DemoContacts *self,
          Kind          kind,
          const char   *name,
          const char   *title,
          const char   *icon)
{
  self->bins[kind] = adw_bin_new ();
  adw_view_stack_add_titled_with_icon (self->stack, self->bins[kind], name, title, icon);
}

static GMenu *
build_primary_menu (void)
{
  GMenu *menu = g_menu_new ();
  GMenu *first = g_menu_new ();
  GMenu *second = g_menu_new ();

  g_menu_append (first, _ ("_Jump to Letter…"), "contacts.jump");
  g_menu_append (first, _ ("_Record Measurements"), "win.probe");
  g_menu_append (first, _ ("_Inspector"), "app.inspector");
  g_menu_append (first, _ ("A_daptive Preview"), "window.adaptive-preview");
  g_menu_append (second, _ ("_Preferences"), "app.preferences");
  g_menu_append (second, _ ("_Keyboard Shortcuts"), "app.shortcuts");
  g_menu_append (second, _ ("_About Priel Demo"), "app.about");
  g_menu_append_section (menu, NULL, G_MENU_MODEL (first));
  g_menu_append_section (menu, NULL, G_MENU_MODEL (second));
  g_object_unref (first);
  g_object_unref (second);

  return menu;
}

static void
demo_contacts_init (DemoContacts *self)
{
  static const GActionEntry entries[] = {
    { .name = "undo", .activate = undo_cb },
    { .name = "jump", .activate = jump_cb },
    { .name = "toast", .parameter_type = "s", .activate = toast_cb },
    { .name = "call", .parameter_type = "s", .activate = swiped_cb },
    { .name = "delete", .parameter_type = "s", .activate = swiped_cb },
  };
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();
  g_autoptr (GMenu) primary = build_primary_menu ();
  g_autoptr (GtkExpression) name_expression = gtk_property_expression_new (DEMO_TYPE_CONTACT, NULL, "name");
  g_autoptr (GtkExpression) initial_expression = gtk_property_expression_new (DEMO_TYPE_CONTACT, NULL, "initial");
  g_autoptr (GtkExpression) favourite_expression = gtk_property_expression_new (DEMO_TYPE_CONTACT, NULL, "favourite");
  GtkSorter          *sorter, *section_sorter;
  GtkSortListModel   *sorted, *favourites_sorted;
  GtkFilterListModel *searched;
  GtkFilter          *bool_filter;
  GtkWidget          *toolbar, *header, *title, *window_title, *search_entry, *menu_button, *bottom, *switcher_bin, *content;

  self->deleted = g_array_new (FALSE, TRUE, sizeof (Deleted));
  g_array_set_clear_func (self->deleted, deleted_clear);
  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), self);
  g_simple_action_set_enabled (G_SIMPLE_ACTION (g_action_map_lookup_action (G_ACTION_MAP (group), "undo")), FALSE);
  gtk_widget_insert_action_group (GTK_WIDGET (self), "contacts", G_ACTION_GROUP (group));
  g_object_set_data_full (G_OBJECT (self), "actions", g_object_ref (group), g_object_unref);

  adw_navigation_page_set_title (ADW_NAVIGATION_PAGE (self), _ ("Contacts"));
  adw_navigation_page_set_tag (ADW_NAVIGATION_PAGE (self), "contacts");

  /* The data: one store the first two pages read, the call log of the third. */
  self->store = demo_contacts_new_store ();
  self->recent = demo_contacts_new_recent (G_LIST_MODEL (self->store));
  self->search_filter = gtk_string_filter_new (gtk_expression_ref (name_expression));
  gtk_string_filter_set_match_mode (self->search_filter, GTK_STRING_FILTER_MATCH_MODE_SUBSTRING);
  gtk_string_filter_set_ignore_case (self->search_filter, TRUE);
  searched = gtk_filter_list_model_new (g_object_ref (G_LIST_MODEL (self->store)), GTK_FILTER (g_object_ref (self->search_filter)));
  sorter = GTK_SORTER (gtk_string_sorter_new (gtk_expression_ref (name_expression)));
  gtk_string_sorter_set_collation (GTK_STRING_SORTER (sorter), GTK_COLLATION_UNICODE);
  section_sorter = GTK_SORTER (gtk_string_sorter_new (gtk_expression_ref (initial_expression)));
  gtk_string_sorter_set_collation (GTK_STRING_SORTER (section_sorter), GTK_COLLATION_UNICODE);
  sorted = gtk_sort_list_model_new (G_LIST_MODEL (searched), sorter);
  gtk_sort_list_model_set_section_sorter (sorted, section_sorter);
  g_object_unref (section_sorter);
  self->selection = gtk_multi_selection_new (G_LIST_MODEL (sorted));

  bool_filter = GTK_FILTER (gtk_bool_filter_new (gtk_expression_ref (favourite_expression)));
  self->favourites = gtk_filter_list_model_new (g_object_ref (G_LIST_MODEL (self->store)), bool_filter);
  favourites_sorted = gtk_sort_list_model_new (g_object_ref (G_LIST_MODEL (self->favourites)),
                                               GTK_SORTER (gtk_string_sorter_new (gtk_expression_ref (name_expression))));

  /* The lists. */
  self->lists[KIND_ALL] = list_new (self, G_LIST_MODEL (self->selection), KIND_ALL);
  self->lists[KIND_FAVOURITES] = g_object_ref_sink (list_new (self, G_LIST_MODEL (favourites_sorted), KIND_FAVOURITES));
  self->lists[KIND_RECENT] = g_object_ref_sink (list_new (self, G_LIST_MODEL (self->recent), KIND_RECENT));
  g_object_unref (favourites_sorted);
  self->pinned = g_object_ref_sink (priel_pinned_header_new ());
  priel_pinned_header_set_child (PRIEL_PINNED_HEADER (self->pinned), GTK_LIST_VIEW (self->lists[KIND_ALL]));

  self->gesture = priel_selection_gesture_new ();
  priel_selection_gesture_set_list (self->gesture, self->lists[KIND_ALL]);
  priel_selection_gesture_set_key_capture_widget (self->gesture, GTK_WIDGET (self));
  g_signal_connect_swapped (self->gesture, "notify::active", G_CALLBACK (update_selection), self);
  g_signal_connect_swapped (self->gesture, "notify::n-selected", G_CALLBACK (update_selection), self);

  self->refresh_view = g_object_ref_sink (priel_refresh_view_new ());
  g_signal_connect_swapped (self->refresh_view, "refresh-requested", G_CALLBACK (refresh_requested_cb), self);
  g_signal_connect_swapped (self->refresh_view, "notify::refreshing", G_CALLBACK (refreshing_changed_cb), self);

  /* The pages and the pager. */
  self->stack = ADW_VIEW_STACK (adw_view_stack_new ());
  add_page (self, KIND_ALL, "all", _ ("All"), "system-users-symbolic");
  add_page (self, KIND_FAVOURITES, "favourites", _ ("Favourites"), "starred-symbolic");
  add_page (self, KIND_RECENT, "recent", _ ("Recent"), "document-open-recent-symbolic");
  self->pager = priel_view_pager_new ();
  priel_view_pager_set_stack (PRIEL_VIEW_PAGER (self->pager), self->stack);
  gtk_widget_set_vexpand (self->pager, TRUE);

  /* The index strip and its bubble float over the first page, on its trailing side. */
  self->all_overlay = g_object_ref_sink (gtk_overlay_new ());
  self->index_strip = demo_index_strip_new ();
  gtk_widget_set_halign (self->index_strip, GTK_ALIGN_END);
  gtk_widget_set_valign (self->index_strip, GTK_ALIGN_FILL);
  gtk_widget_set_margin_top (self->index_strip, 12);
  gtk_widget_set_margin_bottom (self->index_strip, 12);
  {
    GtkWidget *bubble = gtk_label_new (NULL);

    gtk_widget_add_css_class (bubble, "index-bubble");
    gtk_widget_add_css_class (bubble, "osd");
    gtk_widget_add_css_class (bubble, "title-1");
    gtk_widget_set_halign (bubble, GTK_ALIGN_CENTER);
    gtk_widget_set_valign (bubble, GTK_ALIGN_CENTER);
    gtk_widget_set_can_target (bubble, FALSE);
    gtk_accessible_update_property (GTK_ACCESSIBLE (bubble), GTK_ACCESSIBLE_PROPERTY_LABEL, "", -1);
    gtk_widget_set_visible (bubble, FALSE);
    gtk_overlay_add_overlay (GTK_OVERLAY (self->all_overlay), bubble);
    demo_index_strip_set_bubble (DEMO_INDEX_STRIP (self->index_strip), bubble);
  }
  gtk_overlay_add_overlay (GTK_OVERLAY (self->all_overlay), self->index_strip);
  g_signal_connect (self->index_strip, "letter-changed", G_CALLBACK (letter_changed_cb), self);
  g_signal_connect_swapped (self->selection, "items-changed", G_CALLBACK (letters_update), self);
  letters_update (self);

  /* The header bar: the title and, in selection mode, the count. */
  window_title = adw_window_title_new (_ ("Contacts"), "");
  self->count = gtk_label_new (NULL);
  gtk_widget_add_css_class (self->count, "heading");
  self->title_stack = gtk_stack_new ();
  gtk_stack_set_transition_type (GTK_STACK (self->title_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
  gtk_stack_add_named (GTK_STACK (self->title_stack), window_title, "title");
  gtk_stack_add_named (GTK_STACK (self->title_stack), self->count, "count");
  header = adw_header_bar_new ();
  adw_header_bar_set_title_widget (ADW_HEADER_BAR (header), self->title_stack);
  self->header = header;
  self->window_title = window_title;
  self->large_title = demo_large_title_new (window_title);
  demo_large_title_attach_header (self->large_title, header);
  demo_large_title_attach_list (self->large_title, self->lists[KIND_ALL]);
  g_signal_connect_swapped (self->stack, "notify::visible-child-name", G_CALLBACK (visible_page_cb), self);

  self->cancel_button = gtk_button_new_with_mnemonic (_ ("_Cancel"));
  gtk_widget_set_visible (self->cancel_button, FALSE);
  g_signal_connect (self->cancel_button, "clicked", G_CALLBACK (cancel_selection_cb), self);
  adw_header_bar_pack_start (ADW_HEADER_BAR (header), self->cancel_button);
  self->delete_button = gtk_button_new_from_icon_name ("user-trash-symbolic");
  gtk_widget_set_tooltip_text (self->delete_button, _ ("Delete"));
  gtk_widget_add_css_class (self->delete_button, "destructive-action");
  gtk_widget_set_visible (self->delete_button, FALSE);
  g_signal_connect (self->delete_button, "clicked", G_CALLBACK (delete_selection_cb), self);
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), self->delete_button);

  menu_button = gtk_menu_button_new ();
  gtk_menu_button_set_icon_name (GTK_MENU_BUTTON (menu_button), "open-menu-symbolic");
  gtk_menu_button_set_primary (GTK_MENU_BUTTON (menu_button), TRUE);
  gtk_widget_set_tooltip_text (menu_button, _ ("Main Menu"));
  gtk_menu_button_set_menu_model (GTK_MENU_BUTTON (menu_button), G_MENU_MODEL (primary));
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), menu_button);
  self->search_button = gtk_toggle_button_new ();
  gtk_button_set_icon_name (GTK_BUTTON (self->search_button), "system-search-symbolic");
  gtk_widget_set_tooltip_text (self->search_button, _ ("Search"));
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), self->search_button);

  search_entry = gtk_search_entry_new ();
  gtk_editable_set_text (GTK_EDITABLE (search_entry), "");
  gtk_search_entry_set_placeholder_text (GTK_SEARCH_ENTRY (search_entry), _ ("Search contacts"));
  gtk_widget_set_hexpand (search_entry, TRUE);
  self->search_bar = gtk_search_bar_new ();
  gtk_search_bar_set_child (GTK_SEARCH_BAR (self->search_bar), search_entry);
  gtk_search_bar_connect_entry (GTK_SEARCH_BAR (self->search_bar), GTK_EDITABLE (search_entry));
  g_object_bind_property (self->search_button, "active", self->search_bar, "search-mode-enabled",
                          G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
  g_signal_connect (search_entry, "search-changed", G_CALLBACK (search_changed_cb), self);

  /* The switcher at the bottom, under the pager's hand. */
  bottom = adw_view_switcher_bar_new ();
  adw_view_switcher_bar_set_stack (ADW_VIEW_SWITCHER_BAR (bottom), self->stack);
  adw_view_switcher_bar_set_reveal (ADW_VIEW_SWITCHER_BAR (bottom), TRUE);
  switcher_bin = priel_view_switcher_bin_new ();
  priel_view_switcher_bin_set_child (PRIEL_VIEW_SWITCHER_BIN (switcher_bin), bottom);
  priel_view_switcher_bin_set_pager (PRIEL_VIEW_SWITCHER_BIN (switcher_bin), PRIEL_VIEW_PAGER (self->pager));

  self->overlay = ADW_TOAST_OVERLAY (adw_toast_overlay_new ());
  adw_toast_overlay_set_child (self->overlay, self->pager);

  toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), header);
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), self->search_bar);
  adw_toolbar_view_add_bottom_bar (ADW_TOOLBAR_VIEW (toolbar), switcher_bin);
  content = GTK_WIDGET (self->overlay);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), content);
  adw_navigation_page_set_child (ADW_NAVIGATION_PAGE (self), toolbar);

  title = window_title;
  (void) title;
  update_selection (self);
  demo_contacts_set_mouse_drag (self, FALSE);
}

static void
demo_contacts_dispose (GObject *object)
{
  DemoContacts *self = DEMO_CONTACTS (object);

  /* The tracker belongs to the bar title and goes with it; a list header that unbinds later has none. */
  self->large_title = NULL;
  g_clear_handle_id (&self->refresh_timeout, g_source_remove);
  if (self->undo_toast)
    g_signal_handlers_disconnect_by_func (self->undo_toast, toast_dismissed_cb, self);
  self->undo_toast = NULL;
  if (self->gesture)
    g_signal_handlers_disconnect_by_data (self->gesture, self);
  g_clear_object (&self->gesture);
  for (guint i = 0; i < 3; i++) {
    if (self->scrollers[i])
      scroller_set_child (self->scrollers[i], NULL);
    g_clear_object (&self->scrollers[i]);
  }
  g_clear_object (&self->pinned);
  g_clear_object (&self->all_overlay);
  g_clear_object (&self->lists[KIND_FAVOURITES]);
  g_clear_object (&self->lists[KIND_RECENT]);
  g_clear_object (&self->refresh_view);
  g_clear_object (&self->search_filter);
  g_clear_object (&self->selection);
  g_clear_object (&self->favourites);
  g_clear_object (&self->store);
  g_clear_object (&self->recent);
  g_clear_pointer (&self->deleted, g_array_unref);

  G_OBJECT_CLASS (demo_contacts_parent_class)->dispose (object);
}

static void
demo_contacts_class_init (DemoContactsClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = demo_contacts_dispose;
}

DemoContacts *
demo_contacts_new (void)
{
  return g_object_new (DEMO_TYPE_CONTACTS, NULL);
}

/* ---- states and the self-test ---- */

static const char *const state_names[] = { "rest", "scrolled", "selecting", "menu-open", "detail", "deleted" };

gboolean
demo_contacts_state_known (const char *state)
{
  for (guint i = 0; i < G_N_ELEMENTS (state_names); i++) {
    if (g_strcmp0 (state_names[i], state) == 0)
      return TRUE;
  }

  return FALSE;
}

static GtkWidget *
find_context_bin (GtkWidget *widget)
{
  if (PRIEL_IS_CONTEXT_BIN (widget))
    return widget;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_context_bin (child);

    if (found)
      return found;
  }
  return NULL;
}

static gboolean
state_cb (gpointer data)
{
  DemoContacts *self = data;
  const char   *state = g_object_get_data (G_OBJECT (self), "state");

  if (g_str_equal (state, "scrolled")) {
    gtk_adjustment_set_value (scroller_vadjustment (self->scrollers[KIND_ALL]), 1800);
  } else if (g_str_equal (state, "selecting")) {
    demo_contacts_select_row (self, 3);
    gtk_selection_model_select_item (GTK_SELECTION_MODEL (self->selection), 4, FALSE);
    gtk_selection_model_select_item (GTK_SELECTION_MODEL (self->selection), 7, FALSE);
  } else if (g_str_equal (state, "menu-open")) {
    GtkWidget *row = gtk_widget_get_first_child (self->lists[KIND_ALL]);
    GtkWidget *bin;

    for (int i = 0; row && i < 4; i++)
      row = gtk_widget_get_next_sibling (row);
    bin = row ? find_context_bin (row) : NULL;
    if (bin)
      priel_context_bin_popup (PRIEL_CONTEXT_BIN (bin));
  } else if (g_str_equal (state, "detail")) {
    g_autoptr (DemoContact) contact = g_list_model_get_item (G_LIST_MODEL (self->selection), 3);

    open_detail (self, contact);
  } else if (g_str_equal (state, "deleted")) {
    g_autoptr (DemoContact) contact = g_list_model_get_item (G_LIST_MODEL (self->selection), 3);

    delete_contact (self, KIND_ALL, contact);
  }
  g_object_unref (self);

  return G_SOURCE_REMOVE;
}

void
demo_contacts_apply_state (DemoContacts *self,
                           const char   *state)
{
  if (!state || g_str_equal (state, "rest"))
    return;
  g_object_set_data_full (G_OBJECT (self), "state", g_strdup (state), g_free);
  g_timeout_add (900, state_cb, g_object_ref (self));
}

void
demo_contacts_get_parts (DemoContacts      *self,
                         DemoContactsParts *parts)
{
  parts->pager = self->pager;
  parts->all_scroller = self->scrollers[KIND_ALL];
  parts->favourites_scroller = self->scrollers[KIND_FAVOURITES];
  parts->recent_scroller = self->scrollers[KIND_RECENT];
  parts->all_list = self->lists[KIND_ALL];
  parts->recent_list = self->lists[KIND_RECENT];
  parts->refresh_view = self->refresh_view;
  parts->pinned_header = self->pinned;
  parts->index_strip = self->index_strip;
  parts->header = self->header;
  parts->title_widget = self->window_title;
  parts->large_title = self->large_title;
  parts->all_vadjustment = scroller_vadjustment (self->scrollers[KIND_ALL]);
  parts->all_model = G_LIST_MODEL (self->selection);
  parts->gesture = self->gesture;
  parts->stack = self->stack;
  parts->n_contacts = g_list_model_get_n_items (G_LIST_MODEL (self->store));
  parts->n_refreshes = self->n_refreshes;
  parts->n_calls = self->n_calls;
}
