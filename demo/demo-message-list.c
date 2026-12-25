/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-message-list.h"
#include "demo-context-sheet.h"
#include "demo-swipe-registry.h"

#include <adwaita.h>
#include <glib/gi18n.h>
#include <priel.h>

typedef struct
{
  gboolean swipe;
  gboolean context;
  gboolean mouse_drag;
} Config;

static GtkWidget *
new_label (const char *classes[],
           gboolean    end)
{
  GtkWidget *label = gtk_label_new (NULL);

  gtk_label_set_xalign (GTK_LABEL (label), end ? 1 : 0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  if (classes)
    gtk_widget_set_css_classes (label, classes);

  return label;
}

static GtkWidget *
build_message (void)
{
  static const char *dimmed[] = { "caption", "dimmed", "numeric", NULL };
  static const char *dimmed_text[] = { "caption", "dimmed", NULL };
  GtkWidget         *message, *avatar, *column, *top, *sender, *time, *subject, *preview;

  message = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class (message, "message");

  avatar = adw_avatar_new (32, NULL, TRUE);
  gtk_widget_set_valign (avatar, GTK_ALIGN_CENTER);

  column = gtk_box_new (GTK_ORIENTATION_VERTICAL, 3);
  gtk_widget_set_hexpand (column, TRUE);
  gtk_widget_set_valign (column, GTK_ALIGN_CENTER);

  top = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  sender = new_label (NULL, FALSE);
  gtk_widget_set_hexpand (sender, TRUE);
  time = new_label (dimmed, TRUE);
  subject = new_label (NULL, FALSE);
  preview = new_label (dimmed_text, FALSE);

  gtk_box_append (GTK_BOX (top), sender);
  gtk_box_append (GTK_BOX (top), time);
  gtk_box_append (GTK_BOX (column), top);
  gtk_box_append (GTK_BOX (column), subject);
  gtk_box_append (GTK_BOX (column), preview);
  gtk_box_append (GTK_BOX (message), avatar);
  gtk_box_append (GTK_BOX (message), column);

  g_object_set_data (G_OBJECT (message), "avatar", avatar);
  g_object_set_data (G_OBJECT (message), "sender", sender);
  g_object_set_data (G_OBJECT (message), "time", time);
  g_object_set_data (G_OBJECT (message), "subject", subject);
  g_object_set_data (G_OBJECT (message), "preview", preview);

  return message;
}

/* The widget inside the bins: the message box of a list item. */
static GtkWidget *
message_widget (GtkListItem *item)
{
  GtkWidget *child = gtk_list_item_get_child (item);

  if (PRIEL_IS_CONTEXT_BIN (child))
    child = priel_context_bin_get_child (PRIEL_CONTEXT_BIN (child));
  if (PRIEL_IS_SWIPE_BIN (child))
    child = priel_swipe_bin_get_child (PRIEL_SWIPE_BIN (child));
  return child;
}

static PrielSwipeBin *
item_swipe_bin (GtkListItem *item)
{
  GtkWidget *child = gtk_list_item_get_child (item);

  if (PRIEL_IS_CONTEXT_BIN (child))
    child = priel_context_bin_get_child (PRIEL_CONTEXT_BIN (child));
  return PRIEL_IS_SWIPE_BIN (child) ? PRIEL_SWIPE_BIN (child) : NULL;
}

/* Bold type alone is state only a sighted person can read, so an unread row
 * also says so in its accessible description. */
static void
update_unread (DemoMessage      *message,
               GParamSpec *pspec G_GNUC_UNUSED,
               GtkListItem      *item)
{
  GtkWidget     *row = message_widget (item);
  GtkWidget     *sender = g_object_get_data (G_OBJECT (row), "sender");
  GtkWidget     *subject = g_object_get_data (G_OBJECT (row), "subject");
  gboolean       unread = demo_message_get_unread (message);
  PrielSwipeBin *bin = item_swipe_bin (item);

  if (unread) {
    gtk_widget_add_css_class (sender, "heading");
    gtk_widget_add_css_class (subject, "heading");
  } else {
    gtk_widget_remove_css_class (sender, "heading");
    gtk_widget_remove_css_class (subject, "heading");
  }

  gtk_list_item_set_accessible_description (item, unread ? _ ("Unread") : "");

  /* The start action says what it will do. */
  if (bin) {
    PrielSwipeAction *start = priel_swipe_bin_get_start_action (bin);

    if (start) {
      priel_swipe_action_set_title (start, unread ? _ ("Mark as _Read") : _ ("Mark as _Unread"));
      priel_swipe_action_set_icon_name (start, unread ? "mail-read-symbolic" : "mail-unread-symbolic");
    }
  }
}

static void
bind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
         GtkListItem                      *item,
         gpointer user_data                G_GNUC_UNUSED)
{
  DemoMessage     *message = DEMO_MESSAGE (gtk_list_item_get_item (item));
  GtkWidget       *row = message_widget (item);
  g_autofree char *label = NULL;

  adw_avatar_set_text (ADW_AVATAR (g_object_get_data (G_OBJECT (row), "avatar")),
                       demo_message_get_sender (message));
  gtk_label_set_text (GTK_LABEL (g_object_get_data (G_OBJECT (row), "sender")),
                      demo_message_get_sender (message));
  gtk_label_set_text (GTK_LABEL (g_object_get_data (G_OBJECT (row), "time")),
                      demo_message_get_time (message));
  gtk_label_set_text (GTK_LABEL (g_object_get_data (G_OBJECT (row), "subject")),
                      demo_message_get_subject (message));
  gtk_label_set_text (GTK_LABEL (g_object_get_data (G_OBJECT (row), "preview")),
                      demo_message_get_preview (message));

  label = g_strdup_printf ("%s, %s", demo_message_get_sender (message),
                           demo_message_get_subject (message));
  gtk_list_item_set_accessible_label (item, label);

  g_object_set_data (G_OBJECT (gtk_list_item_get_child (item)), "demo-message", message);

  update_unread (message, NULL, item);
  g_signal_connect (message, "notify::unread", G_CALLBACK (update_unread), item);
}

static void
unbind_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
           GtkListItem                      *item,
           gpointer user_data                G_GNUC_UNUSED)
{
  g_signal_handlers_disconnect_by_func (gtk_list_item_get_item (item), update_unread, item);
  g_object_set_data (G_OBJECT (gtk_list_item_get_child (item)), "demo-message", NULL);
}

/* ---- the actions of a row ---- */

static GMenu *
build_menu (gboolean unread)
{
  GMenu *menu = g_menu_new ();
  GMenu *first = g_menu_new ();
  GMenu *second = g_menu_new ();

  g_menu_append (first, unread ? _ ("Mark as _Read") : _ ("Mark as _Unread"), "msg.toggle-read");
  g_menu_append (first, _ ("_Copy Subject"), "msg.copy-subject");
  g_menu_append (second, _ ("_Delete"), "msg.delete");
  g_menu_append_section (menu, NULL, G_MENU_MODEL (first));
  g_menu_append_section (menu, NULL, G_MENU_MODEL (second));
  g_object_unref (first);
  g_object_unref (second);

  return menu;
}

/* The label of the first item says what it will do, so the menu is made when it is about to open. */
static void
setup_menu_cb (PrielContextBin *bin)
{
  DemoMessage *message = g_object_get_data (G_OBJECT (bin), "demo-message");
  g_autoptr (GMenu) menu = NULL;

  if (!message)
    return;
  menu = build_menu (demo_message_get_unread (message));
  priel_context_bin_set_menu_model (bin, G_MENU_MODEL (menu));
  priel_context_bin_set_sheet_title (bin, demo_message_get_subject (message));
}

static void
toggle_read_cb (GSimpleAction *action G_GNUC_UNUSED,
                GVariant *parameter   G_GNUC_UNUSED,
                gpointer              item)
{
  DemoMessage *message = g_object_get_data (item, "demo-message");

  if (message)
    demo_message_set_unread (message, !demo_message_get_unread (message));
}

static void
copy_subject_cb (GSimpleAction *action G_GNUC_UNUSED,
                 GVariant *parameter   G_GNUC_UNUSED,
                 gpointer              item)
{
  DemoMessage *message = g_object_get_data (item, "demo-message");

  if (!message)
    return;
  gdk_clipboard_set_text (gtk_widget_get_clipboard (item), demo_message_get_subject (message));
  gtk_widget_activate_action (item, "win.toast", "s", _ ("Subject copied"));
}

static void
delete_cb (GSimpleAction *action G_GNUC_UNUSED,
           GVariant *parameter   G_GNUC_UNUSED,
           gpointer              item)
{
  DemoMessage *message = g_object_get_data (item, "demo-message");
  GtkWidget   *list = gtk_widget_get_ancestor (item, GTK_TYPE_LIST_VIEW);
  GListModel  *store;
  guint        position;

  if (!message || !list)
    return;
  store = gtk_no_selection_get_model (GTK_NO_SELECTION (gtk_list_view_get_model (GTK_LIST_VIEW (list))));
  if (g_list_store_find (G_LIST_STORE (store), message, &position))
    gtk_widget_activate_action (item, "win.delete", "u", position);
}

static void
setup_cb (GtkSignalListItemFactory *factory G_GNUC_UNUSED,
          GtkListItem                      *item,
          gpointer                          data)
{
  static const GActionEntry entries[] = {
    { .name = "toggle-read", .activate = toggle_read_cb },
    { .name = "copy-subject", .activate = copy_subject_cb },
    { .name = "delete", .activate = delete_cb },
  };
  const Config *config = data;
  GtkWidget    *outer = build_message ();
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();

  if (config->swipe) {
    g_autoptr (PrielSwipeAction) start = g_object_new (PRIEL_TYPE_SWIPE_ACTION,
                                                       "title", _ ("Mark as _Read"),
                                                       "icon-name", "mail-read-symbolic",
                                                       "action-name", "msg.toggle-read", NULL);
    g_autoptr (PrielSwipeAction) end = g_object_new (PRIEL_TYPE_SWIPE_ACTION,
                                                     "title", _ ("_Delete"),
                                                     "icon-name", "user-trash-symbolic",
                                                     "action-name", "msg.delete",
                                                     "role", PRIEL_SWIPE_ROLE_DESTRUCTIVE,
                                                     "dismisses", TRUE, NULL);
    GtkWidget *bin = g_object_new (PRIEL_TYPE_SWIPE_BIN, "start-action", start, "end-action", end,
                                   "allow-mouse-drag", config->mouse_drag, NULL);

    demo_swipe_registry_add (bin);
    priel_swipe_bin_set_child (PRIEL_SWIPE_BIN (bin), outer);
    outer = bin;
  }

  if (config->context) {
    g_autoptr (GMenu) menu = build_menu (TRUE);
    GtkWidget *bin = priel_context_bin_new ();

    priel_context_bin_set_child (PRIEL_CONTEXT_BIN (bin), outer);
    priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (bin), G_MENU_MODEL (menu));
    g_signal_connect (bin, "setup-menu", G_CALLBACK (setup_menu_cb), NULL);
    outer = bin;
  }

  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), outer);
  if (PRIEL_IS_CONTEXT_BIN (outer)) {
    priel_context_bin_add_action_group (PRIEL_CONTEXT_BIN (outer), "msg", G_ACTION_GROUP (group));
    demo_context_sheet_follow_window (PRIEL_CONTEXT_BIN (outer));
  } else {
    gtk_widget_insert_action_group (outer, "msg", G_ACTION_GROUP (group));
  }

  gtk_list_item_set_child (item, outer);
  gtk_list_item_set_activatable (item, TRUE);
  gtk_list_item_set_selectable (item, FALSE);
}

static void
config_free (gpointer data, GClosure *closure G_GNUC_UNUSED)
{
  g_free (data);
}

GtkWidget *
demo_message_list_new (GListModel *model,
                       gboolean    swipe,
                       gboolean    context,
                       gboolean    mouse_drag)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  Config             *config = g_new0 (Config, 1);
  GtkWidget          *list;

  config->swipe = swipe;
  config->context = context;
  config->mouse_drag = mouse_drag;

  g_signal_connect_data (factory, "setup", G_CALLBACK (setup_cb), config, config_free, 0);
  g_signal_connect (factory, "bind", G_CALLBACK (bind_cb), NULL);
  g_signal_connect (factory, "unbind", G_CALLBACK (unbind_cb), NULL);

  list = gtk_list_view_new (GTK_SELECTION_MODEL (gtk_no_selection_new (g_object_ref (model))),
                            factory);
  gtk_list_view_set_single_click_activate (GTK_LIST_VIEW (list), TRUE);
  gtk_widget_add_css_class (list, "message-list");

  return list;
}

static GtkWidget *
find_data (GtkWidget  *widget,
           const char *key)
{
  if (g_object_get_data (G_OBJECT (widget), key))
    return widget;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_data (child, key);

    if (found)
      return found;
  }
  return NULL;
}

DemoMessage *
demo_message_list_get_focused (GtkWidget *list)
{
  GtkRoot   *root = gtk_widget_get_root (list);
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;
  GtkWidget *item;

  while (focus && gtk_widget_get_parent (focus) != list)
    focus = gtk_widget_get_parent (focus);
  item = focus ? find_data (focus, "demo-message") : NULL;

  return item ? g_object_get_data (G_OBJECT (item), "demo-message") : NULL;
}

static GtkWidget *
find_item (GtkWidget   *widget,
           DemoMessage *message)
{
  if (g_object_get_data (G_OBJECT (widget), "demo-message") == message)
    return widget;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    GtkWidget *found = find_item (child, message);

    if (found)
      return found;
  }
  return NULL;
}

GtkWidget *
demo_message_list_find_item (GtkWidget   *list,
                             DemoMessage *message)
{
  return find_item (list, message);
}
