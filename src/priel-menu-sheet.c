/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-menu-sheet-private.h"

#include "priel-dialog-size-private.h"

#define _(s) g_dgettext ("priel", s)

/* docs/design/menu-sheet.md, "Geometry". */
#define CONTENT_WIDTH 360
#define LIST_SPACING 12
#define MARGIN_SIDE 12
#define MARGIN_TOP 6
#define MARGIN_BOTTOM 24

/**
 * PrielMenuSheet:
 *
 * A menu as a bottom sheet, for windows that are too narrow for a popover.
 *
 * The sheet shows a [class@Gio.MenuModel] with rows that a thumb can hit. Each section is a list,
 * each submenu a page of its own. A row closes the sheet and runs its action. Shortcuts are not
 * shown.
 *
 * Use the same model for a [class@Gtk.PopoverMenu] in a wide window and for the sheet in a narrow
 * one, and let the window's breakpoint decide which of them a button opens. Present the sheet
 * like any other dialog:
 *
 * ```c
 * AdwDialog *sheet = priel_menu_sheet_new (menu);
 *
 * adw_dialog_set_title (sheet, file_name);
 * adw_dialog_present (sheet, button);
 * ```
 *
 * Set [property@Adw.Dialog:title] to what the menu is about, such as the name of a file. Without
 * a title it says "Menu".
 *
 * Sections, submenus, check and radio items, icons, `hidden-when` and `action-namespace` work as
 * in a popover menu, and the open sheet follows its model and its actions. An item with a `custom`
 * attribute shows the widget that was added under that name with
 * [method@Priel.MenuSheet.set_custom_child].
 *
 * # Actions
 *
 * Actions with the prefix `win` are those of the window, and those with `app` the application's.
 * Give the sheet every other group with [method@Priel.MenuSheet.add_action_group]. A widget cannot
 * ask GTK about the actions of another widget, so without the group the rows cannot be used. This
 * also goes for actions that a widget class installs.
 *
 * The action runs when [signal@Adw.Dialog::closed] is emitted. The focus is back where it was by
 * then, and the action may present another dialog.
 *
 * # Accessibility
 *
 * The rows are menu items in a menu that has the title as its name.
 */

struct _PrielMenuSheet
{
  AdwDialog parent_instance;

  AdwNavigationView *view;
  GMenuModel        *model;
  GHashTable        *groups;   /* prefix -> GActionGroup */
  GHashTable        *children; /* the id of a custom item -> GtkWidget */
  GHashTable        *watched;  /* the GActionGroups whose signals are connected, borrowed */
  GPtrArray         *pages;    /* Page, borrowed; each belongs to its box */
  guint              rebuild_id;

  GActionGroup *pending_group;
  char         *pending_action;
  GVariant     *pending_target;
};

enum {
  PROP_0,
  PROP_MENU_MODEL,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

G_DEFINE_FINAL_TYPE (PrielMenuSheet, priel_menu_sheet, ADW_TYPE_DIALOG)

/* One menu or submenu on its page. */
typedef struct
{
  PrielMenuSheet *sheet;
  GMenuModel     *model;
  char           *action_namespace;
  GtkWidget      *box;
  GPtrArray      *models; /* this menu and its sections, whose items-changed is connected */
} Page;

typedef enum {
  HIDDEN_NEVER,
  HIDDEN_WHEN_MISSING,
  HIDDEN_WHEN_DISABLED,
} HiddenWhen;

typedef enum {
  ROLE_NORMAL,
  ROLE_CHECK,
  ROLE_RADIO,
} Role;

/* What a row stands for. A submenu has a model and no action. The group is a weak pointer: it may be
 * the window, which has the sheet. */
typedef struct
{
  GActionGroup *group;
  char         *action;
  GVariant     *target;
  HiddenWhen    hidden_when;
  Role          role;
  GtkWidget    *mark;
  GMenuModel   *submenu;
  char         *action_namespace;
} Item;

static void push_page (PrielMenuSheet *self,
                       const char     *title,
                       GMenuModel     *model,
                       const char     *action_namespace);
static void queue_rebuild (PrielMenuSheet *self);

/* ---- actions ---- */

static void
update_row (GtkWidget *row,
            Item      *item)
{
  g_autoptr (GVariantType) type = NULL;
  g_autoptr (GVariant) state = NULL;
  const GVariantType *parameter = NULL;
  gboolean            enabled = FALSE;
  gboolean            can_activate = FALSE;

  if (item->submenu) {
    gtk_widget_set_visible (row, item->hidden_when == HIDDEN_NEVER);
    return;
  }

  if (item->group && g_action_group_query_action (item->group, item->action, &enabled, &parameter, NULL, NULL, &state))
    can_activate = item->target ? parameter && g_variant_is_of_type (item->target, parameter) : !parameter;
  enabled = enabled && can_activate;

  gtk_widget_set_sensitive (row, enabled);
  gtk_widget_set_visible (row, item->hidden_when == HIDDEN_NEVER ||
                                   (item->hidden_when == HIDDEN_WHEN_MISSING ? can_activate : enabled));

  if (item->role != ROLE_NORMAL) {
    gboolean on = FALSE;

    if (can_activate && state)
      on = item->role == ROLE_RADIO ? g_variant_equal (state, item->target)
                                    : g_variant_is_of_type (state, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean (state);
    gtk_check_button_set_active (GTK_CHECK_BUTTON (item->mark), on);
    gtk_accessible_update_state (GTK_ACCESSIBLE (row), GTK_ACCESSIBLE_STATE_CHECKED,
                                 on ? GTK_ACCESSIBLE_TRISTATE_TRUE : GTK_ACCESSIBLE_TRISTATE_FALSE, -1);
  }
}

static Item *
item_of (GtkWidget *row)
{
  return g_object_get_data (G_OBJECT (row), "priel-menu-item");
}

/* The rows of a page, and which of its groups have one to show. */
static void
update_page (Page *page)
{
  for (GtkWidget *group = gtk_widget_get_first_child (page->box); group; group = gtk_widget_get_next_sibling (group)) {
    GtkWidget *list = g_object_get_data (G_OBJECT (group), "priel-menu-list");
    gboolean   any = FALSE;

    for (GtkWidget *row = gtk_widget_get_first_child (list); row; row = gtk_widget_get_next_sibling (row)) {
      Item *item = item_of (row);

      if (item)
        update_row (row, item);
      any |= gtk_widget_get_visible (row);
    }
    gtk_widget_set_visible (group, any);
  }
}

static void
action_changed_cb (PrielMenuSheet *self)
{
  for (guint i = 0; i < self->pages->len; i++)
    update_page (g_ptr_array_index (self->pages, i));
}

static void
group_gone_cb (gpointer data,
               GObject *group)
{
  g_hash_table_remove (PRIEL_MENU_SHEET (data)->watched, group);
}

static void
watch_group (PrielMenuSheet *self,
             GActionGroup   *group)
{
  if (g_hash_table_contains (self->watched, group))
    return;

  g_hash_table_add (self->watched, group);
  g_object_weak_ref (G_OBJECT (group), group_gone_cb, self);
  g_signal_connect_swapped (group, "action-enabled-changed", G_CALLBACK (action_changed_cb), self);
  g_signal_connect_swapped (group, "action-state-changed", G_CALLBACK (action_changed_cb), self);
  /* The type of its state decides what a row looks like. */
  g_signal_connect_swapped (group, "action-added", G_CALLBACK (queue_rebuild), self);
  g_signal_connect_swapped (group, "action-removed", G_CALLBACK (queue_rebuild), self);
}

static void
unwatch_groups (PrielMenuSheet *self)
{
  GHashTableIter iter;
  gpointer       group;

  g_hash_table_iter_init (&iter, self->watched);
  while (g_hash_table_iter_next (&iter, &group, NULL)) {
    g_signal_handlers_disconnect_by_data (group, self);
    g_object_weak_unref (G_OBJECT (group), group_gone_cb, self);
  }
  g_hash_table_remove_all (self->watched);
}

/* The group that has PREFIX, or NULL. */
static GActionGroup *
find_group (PrielMenuSheet *self,
            const char     *prefix)
{
  GActionGroup *group = g_hash_table_lookup (self->groups, prefix);

  if (group)
    return group;

  if (g_str_equal (prefix, "win")) {
    GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (self));

    /* A dialog that its window cannot hold has a window of its own. */
    if (root && !G_IS_ACTION_GROUP (root) && GTK_IS_WINDOW (root))
      root = GTK_ROOT (gtk_window_get_transient_for (GTK_WINDOW (root)));
    return root && G_IS_ACTION_GROUP (root) ? G_ACTION_GROUP (root) : NULL;
  }
  if (g_str_equal (prefix, "app") && g_application_get_default ())
    return G_ACTION_GROUP (g_application_get_default ());

  return NULL;
}

/* ---- rows ---- */

static void
item_free (gpointer data)
{
  Item *item = data;

  g_clear_weak_pointer (&item->group);
  g_clear_object (&item->submenu);
  g_clear_pointer (&item->target, g_variant_unref);
  g_free (item->action);
  g_free (item->action_namespace);
  g_free (item);
}

/* The label without its mnemonic. */
static char *
plain_label (const char *label)
{
  GString *plain = g_string_new (NULL);

  for (const char *c = label; *c; c++) {
    if (*c == '_' && !*++c)
      break;
    g_string_append_c (plain, *c);
  }
  return g_string_free (plain, FALSE);
}

static void
forget_action (PrielMenuSheet *self)
{
  g_clear_object (&self->pending_group);
  g_clear_pointer (&self->pending_action, g_free);
  g_clear_pointer (&self->pending_target, g_variant_unref);
}

static void
row_activated_cb (GtkListBox *list G_GNUC_UNUSED,
                  GtkListBoxRow   *row,
                  PrielMenuSheet  *self)
{
  Item *item = item_of (GTK_WIDGET (row));

  if (!item)
    return;

  if (item->submenu) {
    g_autofree char *title = plain_label (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row)));

    push_page (self, title, item->submenu, item->action_namespace);
    return;
  }

  forget_action (self);
  g_set_object (&self->pending_group, item->group);
  self->pending_action = g_strdup (item->action);
  self->pending_target = item->target ? g_variant_ref (item->target) : NULL;

  g_object_ref (self);
  adw_dialog_close (ADW_DIALOG (self));
  /* The app kept the sheet open. What closes it later is not this row. */
  forget_action (self);
  g_object_unref (self);
}

static char *
join_namespace (const char *outer,
                const char *inner)
{
  if (!inner || !*inner)
    return g_strdup (outer);
  return outer ? g_strconcat (outer, ".", inner, NULL) : g_strdup (inner);
}

static char *
string_attribute (GMenuModel *model,
                  int         index,
                  const char *name)
{
  char *value = NULL;

  g_menu_model_get_item_attribute (model, index, name, "s", &value);
  return value;
}

/* A check button drawn as a radio button: that needs a group, and what turns it off is its row. */
static GtkWidget *
create_mark (Role role)
{
  GtkWidget *mark = gtk_check_button_new ();

  if (role == ROLE_RADIO) {
    GtkWidget *other = g_object_ref_sink (gtk_check_button_new ());

    gtk_check_button_set_group (GTK_CHECK_BUTTON (mark), GTK_CHECK_BUTTON (other));
    g_object_set_data_full (G_OBJECT (mark), "priel-menu-other", other, g_object_unref);
  }
  gtk_widget_set_valign (mark, GTK_ALIGN_CENTER);
  gtk_widget_set_can_focus (mark, FALSE);
  gtk_widget_set_can_target (mark, FALSE);
  gtk_accessible_update_state (GTK_ACCESSIBLE (mark), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
  return mark;
}

static GtkWidget *
create_image (GMenuModel *model,
              int         index)
{
  g_autoptr (GVariant) icon = g_menu_model_get_item_attribute_value (model, index, G_MENU_ATTRIBUTE_ICON, NULL);
  g_autoptr (GIcon) gicon = NULL;
  GtkWidget *image;

  if (!icon)
    icon = g_menu_model_get_item_attribute_value (model, index, "verb-icon", NULL);
  gicon = icon ? g_icon_deserialize (icon) : NULL;
  if (!gicon)
    return NULL;

  image = gtk_image_new_from_gicon (gicon);
  gtk_accessible_update_state (GTK_ACCESSIBLE (image), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
  return image;
}

static GtkWidget *
create_custom_row (PrielMenuSheet *self,
                   const char     *id)
{
  GtkWidget *child = g_hash_table_lookup (self->children, id);
  GtkWidget *row;

  if (!child)
    return NULL;
  if (GTK_IS_LIST_BOX_ROW (child))
    return child;

  row = g_object_new (GTK_TYPE_LIST_BOX_ROW, "activatable", FALSE, "focusable", FALSE, "child", child, NULL);
  return row;
}

static GtkWidget *
create_row (PrielMenuSheet *self,
            GMenuModel     *model,
            int             index,
            const char     *action_namespace)
{
  static const GtkAccessibleRole roles[] = {
    [ROLE_NORMAL] = GTK_ACCESSIBLE_ROLE_MENU_ITEM,
    [ROLE_CHECK] = GTK_ACCESSIBLE_ROLE_MENU_ITEM_CHECKBOX,
    [ROLE_RADIO] = GTK_ACCESSIBLE_ROLE_MENU_ITEM_RADIO,
  };
  g_autofree char *custom = string_attribute (model, index, "custom");
  g_autofree char *label = string_attribute (model, index, G_MENU_ATTRIBUTE_LABEL);
  g_autofree char *name = string_attribute (model, index, G_MENU_ATTRIBUTE_ACTION);
  g_autofree char *hidden_when = string_attribute (model, index, "hidden-when");
  g_autofree char *action = name ? join_namespace (action_namespace, name) : NULL;
  Item            *item;
  GtkWidget       *row, *image;

  if (custom)
    return create_custom_row (self, custom);
  if (!label)
    return NULL;

  item = g_new0 (Item, 1);
  item->submenu = g_menu_model_get_item_link (model, index, G_MENU_LINK_SUBMENU);
  if (!g_strcmp0 (hidden_when, "action-missing"))
    item->hidden_when = HIDDEN_WHEN_MISSING;
  else if (!g_strcmp0 (hidden_when, "action-disabled"))
    item->hidden_when = HIDDEN_WHEN_DISABLED;

  if (item->submenu) {
    g_autofree char *inner = string_attribute (model, index, G_MENU_ATTRIBUTE_ACTION_NAMESPACE);

    item->action_namespace = join_namespace (action_namespace, inner);
  } else if (action && strchr (action, '.')) {
    g_autofree char *prefix = g_strndup (action, strchr (action, '.') - action);

    item->target = g_menu_model_get_item_attribute_value (model, index, G_MENU_ATTRIBUTE_TARGET, NULL);
    item->action = g_strdup (strchr (action, '.') + 1);
    g_set_weak_pointer (&item->group, find_group (self, prefix));
    if (item->group) {
      const GVariantType *state = g_action_group_get_action_state_type (item->group, item->action);

      watch_group (self, item->group);
      if (state && item->target)
        item->role = ROLE_RADIO;
      else if (state && g_variant_type_equal (state, G_VARIANT_TYPE_BOOLEAN))
        item->role = ROLE_CHECK;
    }
  }

  row = g_object_new (ADW_TYPE_ACTION_ROW, "accessible-role", roles[item->role], "activatable", TRUE,
                      "use-markup", FALSE, "use-underline", TRUE, NULL);
  /* Not in the list above: the row's label hears about the properties of one call in reverse, and
   * would read the title as markup. */
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), label);
  g_object_set_data_full (G_OBJECT (row), "priel-menu-item", item, item_free);

  image = create_image (model, index);
  if (image)
    adw_action_row_add_prefix (ADW_ACTION_ROW (row), image);
  if (item->role != ROLE_NORMAL) {
    item->mark = create_mark (item->role);
    adw_action_row_add_prefix (ADW_ACTION_ROW (row), item->mark);
  }
  if (item->submenu) {
    GtkWidget *arrow = gtk_image_new_from_icon_name ("go-next-symbolic");

    gtk_accessible_update_state (GTK_ACCESSIBLE (arrow), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
    adw_action_row_add_suffix (ADW_ACTION_ROW (row), arrow);
    gtk_accessible_update_property (GTK_ACCESSIBLE (row), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, TRUE, -1);
  }
  return row;
}

/* ---- pages ---- */

/* Up and Down go on to the next list. */
static gboolean
keynav_failed_cb (GtkWidget       *list,
                  GtkDirectionType direction)
{
  GtkRoot *root = gtk_widget_get_root (list);

  if (!root || (direction != GTK_DIR_UP && direction != GTK_DIR_DOWN))
    return FALSE;
  return gtk_widget_child_focus (GTK_WIDGET (root), direction == GTK_DIR_UP ? GTK_DIR_TAB_BACKWARD : GTK_DIR_TAB_FORWARD);
}

static GtkWidget *
append_list (Page       *page,
             const char *heading)
{
  GtkWidget *group = adw_preferences_group_new ();
  GtkWidget *list = g_object_new (GTK_TYPE_LIST_BOX, "accessible-role", GTK_ACCESSIBLE_ROLE_GROUP,
                                  "selection-mode", GTK_SELECTION_NONE, NULL);

  if (heading) {
    g_autofree char *plain = plain_label (heading);
    g_autofree char *markup = g_markup_escape_text (plain, -1);

    adw_preferences_group_set_title (ADW_PREFERENCES_GROUP (group), markup);
    gtk_accessible_update_property (GTK_ACCESSIBLE (list), GTK_ACCESSIBLE_PROPERTY_LABEL, plain, -1);
  }
  gtk_widget_add_css_class (list, "boxed-list");
  g_signal_connect (list, "row-activated", G_CALLBACK (row_activated_cb), page->sheet);
  g_signal_connect (list, "keynav-failed", G_CALLBACK (keynav_failed_cb), NULL);
  adw_preferences_group_add (ADW_PREFERENCES_GROUP (group), list);
  g_object_set_data (G_OBJECT (group), "priel-menu-list", list);
  gtk_box_append (GTK_BOX (page->box), group);
  return list;
}

/* Connected for the page and not for the sheet: the page that takes this one's place shows the same
 * model, and is there before this one goes. */
static void
items_changed_cb (Page *page)
{
  queue_rebuild (page->sheet);
}

static void
append_items (Page       *page,
              GMenuModel *model,
              const char *action_namespace,
              const char *heading)
{
  GtkWidget *list = NULL;
  int        n_items = g_menu_model_get_n_items (model);

  g_ptr_array_add (page->models, g_object_ref (model));
  g_signal_connect_swapped (model, "items-changed", G_CALLBACK (items_changed_cb), page);

  for (int i = 0; i < n_items; i++) {
    g_autoptr (GMenuModel) section = g_menu_model_get_item_link (model, i, G_MENU_LINK_SECTION);
    GtkWidget *row;

    if (section) {
      g_autofree char *label = string_attribute (model, i, G_MENU_ATTRIBUTE_LABEL);
      g_autofree char *inner = string_attribute (model, i, G_MENU_ATTRIBUTE_ACTION_NAMESPACE);
      g_autofree char *joined = join_namespace (action_namespace, inner);

      append_items (page, section, joined, label);
      list = NULL;
      continue;
    }

    row = create_row (page->sheet, model, i, action_namespace);
    if (!row)
      continue;
    if (!list) {
      list = append_list (page, heading);
      heading = NULL;
    }
    gtk_list_box_append (GTK_LIST_BOX (list), row);
  }
}

static void
forget_models (Page *page)
{
  for (guint i = 0; i < page->models->len; i++)
    g_signal_handlers_disconnect_by_data (g_ptr_array_index (page->models, i), page);
  g_ptr_array_set_size (page->models, 0);
}

/* The app's widgets outlive the rows they are in. */
static void
release_children (PrielMenuSheet *self,
                  GtkWidget      *box)
{
  GHashTableIter iter;
  gpointer       child;

  g_hash_table_iter_init (&iter, self->children);
  while (g_hash_table_iter_next (&iter, NULL, &child)) {
    GtkWidget *parent = gtk_widget_get_parent (child);

    if (!parent || !gtk_widget_is_ancestor (child, box))
      continue;
    if (GTK_IS_LIST_BOX (parent))
      gtk_list_box_remove (GTK_LIST_BOX (parent), child);
    else if (GTK_IS_LIST_BOX_ROW (parent))
      gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (parent), NULL);
  }
}

static void
build_page (Page *page)
{
  GtkWidget *group;

  forget_models (page);
  release_children (page->sheet, page->box);
  while ((group = gtk_widget_get_first_child (page->box)))
    gtk_box_remove (GTK_BOX (page->box), group);
  append_items (page, page->model, page->action_namespace, NULL);
  update_page (page);
}

static void
page_free (gpointer data)
{
  Page *page = data;

  if (page->sheet) {
    forget_models (page);
    g_ptr_array_remove (page->sheet->pages, page);
  }
  g_ptr_array_unref (page->models);
  g_object_unref (page->model);
  g_free (page->action_namespace);
  g_free (page);
}

static GtkWidget *
first_usable_row (Page *page)
{
  for (GtkWidget *group = gtk_widget_get_first_child (page->box); group; group = gtk_widget_get_next_sibling (group)) {
    GtkWidget *list = g_object_get_data (G_OBJECT (group), "priel-menu-list");

    for (GtkWidget *row = gtk_widget_get_first_child (list); row; row = gtk_widget_get_next_sibling (row)) {
      if (gtk_widget_get_visible (row) && gtk_widget_get_sensitive (row) && gtk_widget_get_focusable (row))
        return row;
    }
  }
  return NULL;
}

static Page *
visible_page (PrielMenuSheet *self)
{
  AdwNavigationPage *visible = adw_navigation_view_get_visible_page (self->view);

  for (guint i = 0; i < self->pages->len; i++) {
    Page *page = g_ptr_array_index (self->pages, i);

    if (visible && gtk_widget_is_ancestor (page->box, GTK_WIDGET (visible)))
      return page;
  }
  return NULL;
}

static AdwNavigationPage *
create_page (PrielMenuSheet *self,
             const char     *title,
             GMenuModel     *model,
             const char     *action_namespace)
{
  Page      *page = g_new0 (Page, 1);
  GtkWidget *scrolled = gtk_scrolled_window_new ();
  GtkWidget *toolbar = adw_toolbar_view_new ();

  page->sheet = self;
  page->model = g_object_ref (model);
  page->action_namespace = g_strdup (action_namespace);
  page->models = g_ptr_array_new_with_free_func (g_object_unref);
  page->box = g_object_new (GTK_TYPE_BOX, "accessible-role", GTK_ACCESSIBLE_ROLE_MENU,
                            "orientation", GTK_ORIENTATION_VERTICAL, "spacing", LIST_SPACING,
                            "margin-start", MARGIN_SIDE, "margin-end", MARGIN_SIDE,
                            "margin-top", MARGIN_TOP, "margin-bottom", MARGIN_BOTTOM, NULL);
  gtk_accessible_update_property (GTK_ACCESSIBLE (page->box), GTK_ACCESSIBLE_PROPERTY_LABEL, title, -1);
  g_ptr_array_add (self->pages, page);
  g_object_set_data_full (G_OBJECT (page->box), "priel-menu-page", page, page_free);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scrolled), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), page->box);
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), scrolled);

  build_page (page);
  return adw_navigation_page_new (toolbar, title);
}

static void
push_page (PrielMenuSheet *self,
           const char     *title,
           GMenuModel     *model,
           const char     *action_namespace)
{
  AdwNavigationPage *page = create_page (self, title, model, action_namespace);
  GtkWidget         *row;

  adw_navigation_view_push (self->view, page);
  row = first_usable_row (visible_page (self));
  if (row)
    gtk_widget_grab_focus (row);
}

static void
rebuild (PrielMenuSheet *self)
{
  Page      *page;
  gboolean   had_focus;
  GtkRoot   *root = gtk_widget_get_root (GTK_WIDGET (self));
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;

  g_clear_handle_id (&self->rebuild_id, g_source_remove);
  had_focus = focus && gtk_widget_is_ancestor (focus, GTK_WIDGET (self->view));

  for (guint i = 0; i < self->pages->len; i++)
    build_page (g_ptr_array_index (self->pages, i));

  page = visible_page (self);
  if (page) {
    GtkWidget *row = first_usable_row (page);

    /* Only a focus that went with its row is given a new one. */
    if (had_focus && row && !gtk_root_get_focus (root))
      gtk_widget_grab_focus (row);
    else if (!root)
      adw_dialog_set_focus (ADW_DIALOG (self), row);
  }
}

static void
rebuild_cb (gpointer data)
{
  PrielMenuSheet *self = data;

  self->rebuild_id = 0;
  rebuild (self);
}

/* Not inside the signal that asks for it: the row whose action it was may still be at work. */
static void
queue_rebuild (PrielMenuSheet *self)
{
  if (!self->rebuild_id)
    self->rebuild_id = g_idle_add_once (rebuild_cb, self);
}

/* The menu itself, as the only page. */
static void
show_menu (PrielMenuSheet *self)
{
  g_autoptr (GMenu) none = NULL;
  AdwNavigationPage *page;
  Page              *built;

  if (!self->model)
    none = g_menu_new ();
  for (guint i = 0; i < self->pages->len; i++)
    release_children (self, ((Page *) g_ptr_array_index (self->pages, i))->box);

  page = create_page (self, adw_dialog_get_title (ADW_DIALOG (self)), self->model ? self->model : G_MENU_MODEL (none), NULL);
  built = g_ptr_array_index (self->pages, self->pages->len - 1);
  adw_navigation_view_replace (self->view, &page, 1);
  g_object_bind_property (self, "title", page, "title", G_BINDING_SYNC_CREATE);
  adw_dialog_set_focus (ADW_DIALOG (self), first_usable_row (built));
}

static void
title_changed_cb (PrielMenuSheet *self)
{
  if (self->pages->len > 0)
    gtk_accessible_update_property (GTK_ACCESSIBLE (((Page *) g_ptr_array_index (self->pages, 0))->box),
                                    GTK_ACCESSIBLE_PROPERTY_LABEL, adw_dialog_get_title (ADW_DIALOG (self)), -1);
}

/* ---- GObject, GtkWidget, AdwDialog ---- */

static void
root (GtkWidget *widget)
{
  PrielMenuSheet *self = PRIEL_MENU_SHEET (widget);

  GTK_WIDGET_CLASS (priel_menu_sheet_parent_class)->root (widget);

  /* The window's actions are known only now. */
  show_menu (self);
}

static void
unroot (GtkWidget *widget)
{
  unwatch_groups (PRIEL_MENU_SHEET (widget));

  GTK_WIDGET_CLASS (priel_menu_sheet_parent_class)->unroot (widget);
}

static void
closed (AdwDialog *dialog)
{
  PrielMenuSheet  *self = PRIEL_MENU_SHEET (dialog);
  GActionGroup    *group = g_steal_pointer (&self->pending_group);
  g_autofree char *action = g_steal_pointer (&self->pending_action);
  g_autoptr (GVariant) target = g_steal_pointer (&self->pending_target);

  if (ADW_DIALOG_CLASS (priel_menu_sheet_parent_class)->closed)
    ADW_DIALOG_CLASS (priel_menu_sheet_parent_class)->closed (dialog);

  if (group) {
    g_action_group_activate_action (group, action, target);
    g_object_unref (group);
  }
}

static void
dispose (GObject *object)
{
  PrielMenuSheet *self = PRIEL_MENU_SHEET (object);

  g_clear_handle_id (&self->rebuild_id, g_source_remove);
  unwatch_groups (self);
  /* Somebody may keep a page for longer than the sheet. */
  for (guint i = 0; i < self->pages->len; i++) {
    Page *page = g_ptr_array_index (self->pages, i);

    forget_models (page);
    page->sheet = NULL;
  }
  g_ptr_array_set_size (self->pages, 0);
  if (self->view) {
    adw_dialog_set_child (ADW_DIALOG (self), NULL);
    self->view = NULL;
  }
  g_hash_table_remove_all (self->children);
  g_clear_object (&self->model);
  forget_action (self);

  G_OBJECT_CLASS (priel_menu_sheet_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  PrielMenuSheet *self = PRIEL_MENU_SHEET (object);

  g_hash_table_unref (self->groups);
  g_hash_table_unref (self->children);
  g_hash_table_unref (self->watched);
  g_ptr_array_unref (self->pages);

  G_OBJECT_CLASS (priel_menu_sheet_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  switch (prop_id) {
  case PROP_MENU_MODEL:
    g_value_set_object (value, PRIEL_MENU_SHEET (object)->model);
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
set_property (GObject      *object,
              guint         prop_id,
              const GValue *value,
              GParamSpec   *pspec)
{
  switch (prop_id) {
  case PROP_MENU_MODEL:
    priel_menu_sheet_set_menu_model (PRIEL_MENU_SHEET (object), g_value_get_object (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_menu_sheet_class_init (PrielMenuSheetClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;
  widget_class->root = root;
  widget_class->unroot = unroot;
  ADW_DIALOG_CLASS (klass)->closed = closed;

  /**
   * PrielMenuSheet:menu-model:
   *
   * The menu.
   */
  props[PROP_MENU_MODEL] = g_param_spec_object ("menu-model", NULL, NULL, G_TYPE_MENU_MODEL,
                                                G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);
}

static void
priel_menu_sheet_init (PrielMenuSheet *self)
{
  self->groups = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  self->children = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  self->watched = g_hash_table_new (NULL, NULL);
  self->pages = g_ptr_array_new ();

  self->view = ADW_NAVIGATION_VIEW (adw_navigation_view_new ());
  adw_navigation_view_set_vhomogeneous (self->view, FALSE);

  adw_dialog_set_title (ADW_DIALOG (self), _ ("Menu"));
  priel_dialog_fill (ADW_DIALOG (self), GTK_WIDGET (self->view), CONTENT_WIDTH, ADW_LENGTH_UNIT_PX);
  g_signal_connect (self, "notify::title", G_CALLBACK (title_changed_cb), NULL);
  show_menu (self);
}

/* ---- public API ---- */

/**
 * priel_menu_sheet_new:
 * @menu_model: (nullable): the menu
 *
 * Creates a sheet for a menu.
 *
 * Returns: (transfer floating): the new sheet, to be presented
 */
AdwDialog *
priel_menu_sheet_new (GMenuModel *menu_model)
{
  g_return_val_if_fail (menu_model == NULL || G_IS_MENU_MODEL (menu_model), NULL);

  return g_object_new (PRIEL_TYPE_MENU_SHEET, "menu-model", menu_model, NULL);
}

/**
 * priel_menu_sheet_get_menu_model:
 * @self: a menu sheet
 *
 * Gets the menu.
 *
 * Returns: (transfer none) (nullable): the menu
 */
GMenuModel *
priel_menu_sheet_get_menu_model (PrielMenuSheet *self)
{
  g_return_val_if_fail (PRIEL_IS_MENU_SHEET (self), NULL);

  return self->model;
}

/**
 * priel_menu_sheet_set_menu_model:
 * @self: a menu sheet
 * @menu_model: (nullable): the menu
 *
 * Sets the menu.
 *
 * An open sheet goes back to its first page.
 */
void
priel_menu_sheet_set_menu_model (PrielMenuSheet *self,
                                 GMenuModel     *menu_model)
{
  g_return_if_fail (PRIEL_IS_MENU_SHEET (self));
  g_return_if_fail (menu_model == NULL || G_IS_MENU_MODEL (menu_model));

  if (!g_set_object (&self->model, menu_model))
    return;

  show_menu (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_MENU_MODEL]);
}

/**
 * priel_menu_sheet_add_action_group:
 * @self: a menu sheet
 * @prefix: the prefix that the group's actions have in the menu
 * @group: the actions
 *
 * Tells the sheet where the actions with a prefix are.
 *
 * The actions of the window and of the application are found without it. A group for `win` or
 * `app` takes the place of theirs.
 */
void
priel_menu_sheet_add_action_group (PrielMenuSheet *self,
                                   const char     *prefix,
                                   GActionGroup   *group)
{
  g_return_if_fail (PRIEL_IS_MENU_SHEET (self));
  g_return_if_fail (prefix != NULL);
  g_return_if_fail (G_IS_ACTION_GROUP (group));

  g_hash_table_replace (self->groups, g_strdup (prefix), g_object_ref (group));
  rebuild (self);
}

/**
 * priel_menu_sheet_set_custom_child:
 * @self: a menu sheet
 * @id: the `custom` attribute of the menu item it stands for
 * @child: (nullable): a widget
 *
 * Sets the widget that is shown where the menu has an item with a `custom` attribute.
 *
 * A [class@Gtk.ListBoxRow] becomes a row of its list, any other widget is put into one. The sheet
 * neither closes nor runs anything for it.
 */
void
priel_menu_sheet_set_custom_child (PrielMenuSheet *self,
                                   const char     *id,
                                   GtkWidget      *child)
{
  g_return_if_fail (PRIEL_IS_MENU_SHEET (self));
  g_return_if_fail (id != NULL);
  g_return_if_fail (child == NULL || GTK_IS_WIDGET (child));

  if (child == g_hash_table_lookup (self->children, id))
    return;
  g_return_if_fail (child == NULL || gtk_widget_get_parent (child) == NULL);

  for (guint i = 0; i < self->pages->len; i++)
    release_children (self, ((Page *) g_ptr_array_index (self->pages, i))->box);
  if (child)
    g_hash_table_replace (self->children, g_strdup (id), g_object_ref_sink (child));
  else
    g_hash_table_remove (self->children, id);
  rebuild (self);
}

/* ---- the test seam ---- */

AdwNavigationView *
priel_menu_sheet_get_navigation_view (PrielMenuSheet *self)
{
  return self->view;
}

GtkWidget *
priel_menu_sheet_get_menu_box (PrielMenuSheet *self)
{
  Page *page = visible_page (self);

  return page ? page->box : NULL;
}
