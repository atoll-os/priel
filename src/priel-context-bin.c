/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-context-bin-private.h"

#include <adwaita.h>

#include "ebb-haptics.h"
#include "priel-adwaita-preset.h"
#include "priel-menu-sheet.h"
#include "priel-stylesheet-private.h"

/**
 * PrielContextBin:
 *
 * A bin that gives a row a context menu.
 *
 * `PrielContextBin` opens the menu from [property@Priel.ContextBin:menu-model] on a secondary
 * click, on a long press with a finger, and on the Menu key or <kbd>Shift</kbd>+<kbd>F10</kbd>.
 * The menu looks like the context menus of libadwaita's own widgets.
 *
 * Put the bin directly into the row, as the row's child, and add the `flush-rows` style class to
 * the list, so that the row's edges open the menu too. The bin marks the row while the menu is
 * open and tells assistive technology that the row has a menu.
 *
 * A context menu is a shortcut and never the only way to reach an action. A long press cannot be
 * discovered, and not everyone can hold a finger still. Offer each item somewhere else as well:
 * on the page the row opens, in a selection mode, or behind a button in the row whose action is
 * `menu.popup`.
 *
 * Use [signal@Priel.ContextBin::setup-menu] to bring the menu up to date just before it opens.
 * In a `GtkListView` this is where the menu learns which item its row shows now.
 *
 * # As a sheet
 *
 * In a narrow window a long press can open the menu as a [class@Priel.MenuSheet]: turn on
 * [property@Priel.ContextBin:sheet] there, for example with an [class@Adw.Breakpoint] or a binding.
 * A mouse and the keyboard open the popover all the same.
 *
 * A sheet is not inside the row and cannot ask the widgets around it for their actions. It finds those
 * of the window and of the application. Give the bin every other group with
 * [method@Priel.ContextBin.add_action_group], which also takes the place of
 * [method@Gtk.Widget.insert_action_group].
 *
 * To give the same row swipe actions, put a swipe bin into the context bin and add its menu to
 * the menu.
 *
 * For a popover that is not a menu, use `GtkPopoverBin`.
 *
 * # CSS nodes
 *
 * ```
 * row[.has-open-popup]
 * └── context-bin
 *     └── popoverbin
 *         ├── <child>[.has-open-popup]
 *         └── popover.menu
 * ```
 *
 * # Accessibility
 *
 * `PrielContextBin` uses the `GTK_ACCESSIBLE_ROLE_GROUP` role. While it has a menu, the row it
 * sits in has the `has-popup` property, and the bin itself when it has no row.
 */

struct _PrielContextBin
{
  GtkWidget parent_instance;

  GtkWidget  *inner;
  GtkWidget  *popover;
  GMenuModel *menu_model;
  gulong      items_changed_id;

  GtkWidget          *host;
  GtkEventController *host_shortcuts;

  gboolean    use_sheet;
  char       *sheet_title;
  GHashTable *groups;
  AdwDialog  *sheet;
  GtkGesture *sheet_press;

  gboolean touch_down;
  gboolean last_touch;
  gboolean last_input_touch;
  gboolean in_setup;
  gboolean dirty;
  guint    idle_id;

  EbbHaptics *haptics;
  guint       haptic_count;
};

enum {
  PROP_0,
  PROP_CHILD,
  PROP_MENU_MODEL,
  PROP_SHEET,
  PROP_SHEET_TITLE,
  N_PROPS
};

enum {
  SIGNAL_SETUP_MENU,
  N_SIGNALS
};

static GParamSpec *props[N_PROPS];
static guint       signals[N_SIGNALS];

static GtkBuildableIface *parent_buildable_iface;

static void priel_context_bin_buildable_init (GtkBuildableIface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (PrielContextBin, priel_context_bin, GTK_TYPE_WIDGET, G_IMPLEMENT_INTERFACE (GTK_TYPE_BUILDABLE, priel_context_bin_buildable_init))

static void sync_menu (PrielContextBin *self,
                       gboolean         can_remove);

static gboolean
has_menu (PrielContextBin *self)
{
  return self->menu_model && g_menu_model_get_n_items (self->menu_model) > 0;
}

/* ---- the host's marks ---- */

static gboolean
host_popup_cb (GtkWidget *widget G_GNUC_UNUSED,
               GVariant *args    G_GNUC_UNUSED,
               gpointer          user_data)
{
  PrielContextBin *self = user_data;

  gtk_popover_bin_popup (GTK_POPOVER_BIN (self->inner));
  return TRUE;
}

static void
update_marks (PrielContextBin *self)
{
  gboolean   menu = has_menu (self);
  GtkWidget *target = self->host ? self->host : GTK_WIDGET (self);

  if (menu)
    gtk_accessible_update_property (GTK_ACCESSIBLE (target), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, TRUE, -1);
  else
    gtk_accessible_reset_property (GTK_ACCESSIBLE (target), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP);

  if (!self->host)
    return;

  if (menu && !self->host_shortcuts) {
    /* gtk_shortcut_trigger_create_for_menu () is GTK 4.24; below it, the same two keys by hand. */
#if GTK_CHECK_VERSION(4, 23, 0)
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GtkShortcutTrigger *trigger = gtk_shortcut_trigger_create_for_menu ();
    G_GNUC_END_IGNORE_DEPRECATIONS
#else
    GtkShortcutTrigger *trigger = gtk_alternative_trigger_new (gtk_keyval_trigger_new (GDK_KEY_Menu, 0),
                                                               gtk_keyval_trigger_new (GDK_KEY_F10, GDK_SHIFT_MASK));
#endif
    GtkShortcut *shortcut = gtk_shortcut_new (trigger, gtk_callback_action_new (host_popup_cb, self, NULL));

    self->host_shortcuts = gtk_shortcut_controller_new ();
    gtk_shortcut_controller_add_shortcut (GTK_SHORTCUT_CONTROLLER (self->host_shortcuts), shortcut);
    gtk_widget_add_controller (self->host, self->host_shortcuts);
  } else if (!menu && self->host_shortcuts) {
    gtk_widget_remove_controller (self->host, self->host_shortcuts);
    self->host_shortcuts = NULL;
  }
}

static GtkWidget *
find_host (PrielContextBin *self)
{
  GtkWidget *parent = gtk_widget_get_parent (GTK_WIDGET (self));
  GtkWidget *grand;

  if (!parent)
    return NULL;
  if (GTK_IS_LIST_BOX_ROW (parent))
    return parent;

  grand = gtk_widget_get_parent (parent);
  if (grand && GTK_IS_LIST_VIEW (grand))
    return parent;

  return NULL;
}

static void
release_host (PrielContextBin *self)
{
  GtkWidget *target = self->host ? self->host : GTK_WIDGET (self);

  gtk_accessible_reset_property (GTK_ACCESSIBLE (target), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP);
  if (self->host) {
    if (self->host_shortcuts)
      gtk_widget_remove_controller (self->host, self->host_shortcuts);
    gtk_widget_remove_css_class (self->host, "has-open-popup");
  }
  self->host_shortcuts = NULL;
  self->host = NULL;
}

/* ---- the popover ---- */

static void
fire_haptic (PrielContextBin *self)
{
  self->haptic_count++;

  if (!self->haptics) {
    GApplication *app = g_application_get_default ();
    const char   *id = app ? g_application_get_application_id (app) : NULL;

    self->haptics = ebb_haptics_new (id ? id : "eu.jumplink.Priel", priel_adwaita_haptic_names (), NULL);
  }
  ebb_haptics_fire (self->haptics, EBB_HAPTIC_LONG_PRESS);
}

static void
popover_map_cb (PrielContextBin *self)
{
  if (self->host)
    gtk_widget_add_css_class (self->host, "has-open-popup");
  if (self->last_touch)
    fire_haptic (self);
}

static gboolean
idle_sync_cb (gpointer data)
{
  PrielContextBin *self = data;

  self->idle_id = 0;
  if (self->dirty && !(self->popover && gtk_widget_get_mapped (self->popover)))
    sync_menu (self, TRUE);
  return G_SOURCE_REMOVE;
}

static void
popover_unmap_cb (PrielContextBin *self)
{
  if (self->host)
    gtk_widget_remove_css_class (self->host, "has-open-popup");

  /* A change that had to wait for the menu to close. Not inside the popover's own signal. */
  if (self->dirty && !self->idle_id)
    self->idle_id = g_idle_add (idle_sync_cb, self);
}

/* The moment before every opening, from every input: GtkPopoverBin sets the point, then pops up. */
static void
popover_pointing_to_cb (PrielContextBin *self)
{
  GdkRectangle rect;

  if (gtk_widget_get_visible (self->popover))
    return;

  self->last_touch = self->touch_down && gtk_popover_get_pointing_to (GTK_POPOVER (self->popover), &rect);

  self->in_setup = TRUE;
  g_signal_emit (self, signals[SIGNAL_SETUP_MENU], 0);
  self->in_setup = FALSE;

  if (self->dirty)
    sync_menu (self, FALSE);
}

static gboolean
back_cb (GtkWidget         *widget,
         GVariant *args     G_GNUC_UNUSED,
         gpointer user_data G_GNUC_UNUSED)
{
  gtk_popover_popdown (GTK_POPOVER (widget));
  return TRUE;
}

static gboolean
back_alt_left_cb (GtkWidget *widget,
                  GVariant  *args,
                  gpointer   user_data)
{
  if (gtk_widget_get_direction (widget) == GTK_TEXT_DIR_RTL)
    return FALSE;
  return back_cb (widget, args, user_data);
}

static gboolean
back_alt_right_cb (GtkWidget *widget,
                   GVariant  *args,
                   gpointer   user_data)
{
  if (gtk_widget_get_direction (widget) != GTK_TEXT_DIR_RTL)
    return FALSE;
  return back_cb (widget, args, user_data);
}

static void
add_back_shortcut (GtkShortcutController *controller,
                   guint                  keyval,
                   GdkModifierType        modifiers,
                   GtkShortcutFunc        func)
{
  gtk_shortcut_controller_add_shortcut (controller,
                                        gtk_shortcut_new (gtk_keyval_trigger_new (keyval, modifiers),
                                                          gtk_callback_action_new (func, NULL, NULL)));
}

static GtkWidget *
create_popover (PrielContextBin *self)
{
  GtkWidget          *popover = gtk_popover_menu_new_from_model (self->menu_model);
  GtkEventController *back = gtk_shortcut_controller_new ();

  gtk_popover_set_position (GTK_POPOVER (popover), GTK_POS_BOTTOM);
  gtk_popover_set_has_arrow (GTK_POPOVER (popover), FALSE);
  gtk_widget_set_halign (popover, GTK_ALIGN_START);

  /* Back closes the menu and the page stays (docs/design/context-bin.md, decision 7). */
  gtk_event_controller_set_propagation_phase (back, GTK_PHASE_CAPTURE);
  add_back_shortcut (GTK_SHORTCUT_CONTROLLER (back), GDK_KEY_Back, 0, back_cb);
  add_back_shortcut (GTK_SHORTCUT_CONTROLLER (back), GDK_KEY_Left, GDK_ALT_MASK, back_alt_left_cb);
  add_back_shortcut (GTK_SHORTCUT_CONTROLLER (back), GDK_KEY_Right, GDK_ALT_MASK, back_alt_right_cb);
  gtk_widget_add_controller (popover, back);

  g_signal_connect_swapped (popover, "map", G_CALLBACK (popover_map_cb), self);
  g_signal_connect_swapped (popover, "unmap", G_CALLBACK (popover_unmap_cb), self);
  g_signal_connect_swapped (popover, "notify::pointing-to", G_CALLBACK (popover_pointing_to_cb), self);
  return popover;
}

/* Brings the inner bin, the popover and the host's marks in line with the model. A popover that
 * is open, or about to open, is never taken away: the change waits for it to close. */
static void
sync_menu (PrielContextBin *self,
           gboolean         can_remove)
{
  if (has_menu (self)) {
    if (!self->popover) {
      self->popover = create_popover (self);
      gtk_popover_bin_set_popover (GTK_POPOVER_BIN (self->inner), self->popover);
    } else if (gtk_popover_menu_get_menu_model (GTK_POPOVER_MENU (self->popover)) != self->menu_model) {
      gtk_popover_menu_set_menu_model (GTK_POPOVER_MENU (self->popover), self->menu_model);
    }
    gtk_popover_bin_set_handle_input (GTK_POPOVER_BIN (self->inner), TRUE);
    self->dirty = FALSE;
  } else if (self->popover) {
    if (!can_remove || self->in_setup || gtk_widget_get_mapped (self->popover)) {
      /* Empty until it closes: the items it showed belong to what the row was before. An empty
       * model and not NULL, which GTK warns about when the menu pops up. */
      g_autoptr (GMenu) none = g_menu_new ();

      gtk_popover_menu_set_menu_model (GTK_POPOVER_MENU (self->popover), G_MENU_MODEL (none));
      self->dirty = TRUE;
      update_marks (self);
      return;
    }
    g_signal_handlers_disconnect_by_data (self->popover, self);
    gtk_popover_bin_set_handle_input (GTK_POPOVER_BIN (self->inner), FALSE);
    gtk_popover_bin_set_popover (GTK_POPOVER_BIN (self->inner), NULL);
    self->popover = NULL;
    self->dirty = FALSE;
  } else {
    gtk_popover_bin_set_handle_input (GTK_POPOVER_BIN (self->inner), FALSE);
    self->dirty = FALSE;
  }

  update_marks (self);
}

/* ---- the sheet ---- */

static void
sheet_closed_cb (PrielContextBin *self)
{
  g_clear_weak_pointer (&self->sheet);
  if (self->host)
    gtk_widget_remove_css_class (self->host, "has-open-popup");
}

static void
force_close_cb (gpointer data)
{
  g_autoptr (AdwDialog) sheet = data;

  if (gtk_widget_get_root (GTK_WIDGET (sheet)))
    adw_dialog_force_close (sheet);
}

/* Takes the sheet away without a word of the app: its menu belongs to a row that is gone. Not at once: the
 * window may be coming apart just now, and closing takes the sheet out of it. */
static void
drop_sheet (PrielContextBin *self)
{
  AdwDialog *sheet = self->sheet;

  if (!sheet)
    return;

  g_signal_handlers_disconnect_by_data (sheet, self);
  sheet_closed_cb (self);
  g_idle_add_once (force_close_cb, g_object_ref (sheet));
}

static gboolean
present_sheet (PrielContextBin *self)
{
  GHashTableIter iter;
  gpointer       prefix, group;

  if (self->sheet)
    return FALSE;

  self->in_setup = TRUE;
  g_signal_emit (self, signals[SIGNAL_SETUP_MENU], 0);
  self->in_setup = FALSE;
  if (self->dirty)
    sync_menu (self, TRUE);
  if (!has_menu (self) || !gtk_widget_get_mapped (GTK_WIDGET (self)))
    return FALSE;

  g_set_weak_pointer (&self->sheet, priel_menu_sheet_new (self->menu_model));
  if (self->sheet_title)
    adw_dialog_set_title (self->sheet, self->sheet_title);
  g_hash_table_iter_init (&iter, self->groups);
  while (g_hash_table_iter_next (&iter, &prefix, &group))
    priel_menu_sheet_add_action_group (PRIEL_MENU_SHEET (self->sheet), prefix, group);
  g_signal_connect_swapped (self->sheet, "closed", G_CALLBACK (sheet_closed_cb), self);

  if (self->host)
    gtk_widget_add_css_class (self->host, "has-open-popup");
  adw_dialog_present (self->sheet, GTK_WIDGET (self));
  return TRUE;
}

static void
sheet_pressed_cb (GtkGesture      *gesture,
                  double x         G_GNUC_UNUSED,
                  double y         G_GNUC_UNUSED,
                  PrielContextBin *self)
{
  gtk_gesture_set_state (gesture, GTK_EVENT_SEQUENCE_CLAIMED);
  if (present_sheet (self))
    fire_haptic (self);
}

static void
popup_menu (PrielContextBin *self)
{
  if (self->use_sheet && self->last_input_touch)
    present_sheet (self);
  else if (self->popover)
    gtk_popover_bin_popup (GTK_POPOVER_BIN (self->inner));
}

static void
popup_action_cb (GSimpleAction *action G_GNUC_UNUSED,
                 GVariant *parameter   G_GNUC_UNUSED,
                 gpointer              data)
{
  popup_menu (data);
}

/* The inner bin opens its popover for every long press and every `menu.popup`. Below it, on the content,
 * both come here first. */
static void
sync_sheet_input (PrielContextBin *self)
{
  GtkWidget *child = gtk_popover_bin_get_child (GTK_POPOVER_BIN (self->inner));
  gboolean   on = self->use_sheet && child && has_menu (self);

  if (self->sheet_press && (!on || gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (self->sheet_press)) != child)) {
    GtkWidget *old = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (self->sheet_press));

    if (old) {
      gtk_widget_insert_action_group (old, "menu", NULL);
      gtk_widget_remove_controller (old, GTK_EVENT_CONTROLLER (self->sheet_press));
    }
    g_clear_object (&self->sheet_press);
  }

  if (on && !self->sheet_press) {
    static const GActionEntry entries[] = { { .name = "popup", .activate = popup_action_cb } };
    g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();

    g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), self);
    gtk_widget_insert_action_group (child, "menu", G_ACTION_GROUP (group));

    self->sheet_press = g_object_ref (gtk_gesture_long_press_new ());
    gtk_gesture_single_set_touch_only (GTK_GESTURE_SINGLE (self->sheet_press), TRUE);
    g_signal_connect (self->sheet_press, "pressed", G_CALLBACK (sheet_pressed_cb), self);
    gtk_widget_add_controller (child, GTK_EVENT_CONTROLLER (self->sheet_press));
  }
}

static void
model_changed (PrielContextBin *self)
{
  gboolean open = self->in_setup || (self->popover && gtk_widget_get_mapped (self->popover));

  sync_menu (self, !open);
  sync_sheet_input (self);
  if (self->sheet) {
    if (has_menu (self))
      priel_menu_sheet_set_menu_model (PRIEL_MENU_SHEET (self->sheet), self->menu_model);
    else
      drop_sheet (self);
  }
}

static void
items_changed_cb (GMenuModel *model G_GNUC_UNUSED,
                  guint position    G_GNUC_UNUSED,
                  guint removed     G_GNUC_UNUSED,
                  guint added       G_GNUC_UNUSED,
                  gpointer          user_data)
{
  model_changed (user_data);
}

static gboolean
touch_event_cb (GtkEventControllerLegacy *controller G_GNUC_UNUSED,
                GdkEvent                            *event,
                gpointer                             user_data)
{
  PrielContextBin *self = user_data;

  switch (gdk_event_get_event_type (event)) {
  case GDK_TOUCH_BEGIN:
    self->touch_down = TRUE;
    self->last_input_touch = TRUE;
    break;
  case GDK_BUTTON_PRESS:
  case GDK_KEY_PRESS:
    self->last_input_touch = FALSE;
    break;
  case GDK_TOUCH_END:
  case GDK_TOUCH_CANCEL:
    self->touch_down = FALSE;
    break;
  default:
    break;
  }
  return GDK_EVENT_PROPAGATE;
}

/* ---- GtkWidget ---- */

static void
root (GtkWidget *widget)
{
  PrielContextBin *self = PRIEL_CONTEXT_BIN (widget);

  GTK_WIDGET_CLASS (priel_context_bin_parent_class)->root (widget);

  priel_stylesheet_add (gtk_widget_get_display (widget), "context-bin");

  gtk_accessible_reset_property (GTK_ACCESSIBLE (self), GTK_ACCESSIBLE_PROPERTY_HAS_POPUP);
  self->host = find_host (self);
  update_marks (self);
  if (self->host && self->popover && gtk_widget_get_mapped (self->popover))
    gtk_widget_add_css_class (self->host, "has-open-popup");
}

static void
unroot (GtkWidget *widget)
{
  PrielContextBin *self = PRIEL_CONTEXT_BIN (widget);

  drop_sheet (self);
  release_host (self);

  GTK_WIDGET_CLASS (priel_context_bin_parent_class)->unroot (widget);
}

static void
dispose (GObject *object)
{
  PrielContextBin *self = PRIEL_CONTEXT_BIN (object);

  if (self->idle_id) {
    g_source_remove (self->idle_id);
    self->idle_id = 0;
  }
  drop_sheet (self);
  if (self->use_sheet) {
    self->use_sheet = FALSE;
    sync_sheet_input (self);
  }
  if (self->popover)
    g_signal_handlers_disconnect_by_data (self->popover, self);
  self->popover = NULL;
  if (self->menu_model) {
    g_clear_signal_handler (&self->items_changed_id, self->menu_model);
    g_clear_object (&self->menu_model);
  }
  g_clear_pointer (&self->inner, gtk_widget_unparent);

  G_OBJECT_CLASS (priel_context_bin_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  PrielContextBin *self = PRIEL_CONTEXT_BIN (object);

  g_clear_pointer (&self->haptics, ebb_haptics_free);
  g_clear_pointer (&self->groups, g_hash_table_unref);
  g_free (self->sheet_title);

  G_OBJECT_CLASS (priel_context_bin_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielContextBin *self = PRIEL_CONTEXT_BIN (object);

  switch (prop_id) {
  case PROP_CHILD:
    g_value_set_object (value, priel_context_bin_get_child (self));
    break;
  case PROP_MENU_MODEL:
    g_value_set_object (value, self->menu_model);
    break;
  case PROP_SHEET:
    g_value_set_boolean (value, self->use_sheet);
    break;
  case PROP_SHEET_TITLE:
    g_value_set_string (value, self->sheet_title);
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
  PrielContextBin *self = PRIEL_CONTEXT_BIN (object);

  switch (prop_id) {
  case PROP_CHILD:
    priel_context_bin_set_child (self, g_value_get_object (value));
    break;
  case PROP_MENU_MODEL:
    priel_context_bin_set_menu_model (self, g_value_get_object (value));
    break;
  case PROP_SHEET:
    priel_context_bin_set_sheet (self, g_value_get_boolean (value));
    break;
  case PROP_SHEET_TITLE:
    priel_context_bin_set_sheet_title (self, g_value_get_string (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_context_bin_class_init (PrielContextBinClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;
  widget_class->root = root;
  widget_class->unroot = unroot;

  /**
   * PrielContextBin:child:
   *
   * The row's content.
   */
  props[PROP_CHILD] = g_param_spec_object ("child", NULL, NULL, GTK_TYPE_WIDGET,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielContextBin:menu-model:
   *
   * The menu. `NULL`, or a model without items, means no menu: nothing opens and nothing is
   * claimed.
   */
  props[PROP_MENU_MODEL] = g_param_spec_object ("menu-model", NULL, NULL, G_TYPE_MENU_MODEL,
                                                G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielContextBin:sheet:
   *
   * Whether a long press opens the menu as a sheet.
   *
   * For a narrow window. A button in the row whose action is `menu.popup` opens the sheet too when it was
   * tapped with a finger. A mouse and the keyboard open the popover.
   *
   * It does not change a menu that is open.
   */
  props[PROP_SHEET] = g_param_spec_boolean ("sheet", NULL, NULL, FALSE,
                                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielContextBin:sheet-title:
   *
   * The title of the sheet, best the name of what the row shows.
   *
   * `NULL` leaves the title of [class@Priel.MenuSheet].
   */
  props[PROP_SHEET_TITLE] = g_param_spec_string ("sheet-title", NULL, NULL, NULL,
                                                 G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  /**
   * PrielContextBin::setup-menu:
   *
   * Emitted before every opening, from every input, while the menu is not yet visible.
   *
   * The handler brings the menu up to date for this row: it sets the state of the actions, or
   * sets another [property@Priel.ContextBin:menu-model]. It is not emitted while the bin has no
   * menu.
   */
  signals[SIGNAL_SETUP_MENU] = g_signal_new ("setup-menu", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                             0, NULL, NULL, NULL, G_TYPE_NONE, 0);

  gtk_widget_class_set_layout_manager_type (widget_class, GTK_TYPE_BIN_LAYOUT);
  gtk_widget_class_set_css_name (widget_class, "context-bin");
  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_GROUP);
}

static void
priel_context_bin_init (PrielContextBin *self)
{
  GtkEventController *legacy;

  self->groups = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  self->inner = gtk_popover_bin_new ();
  gtk_popover_bin_set_handle_input (GTK_POPOVER_BIN (self->inner), FALSE);
  gtk_widget_set_parent (self->inner, GTK_WIDGET (self));

  legacy = gtk_event_controller_legacy_new ();
  gtk_event_controller_set_propagation_phase (legacy, GTK_PHASE_CAPTURE);
  g_signal_connect (legacy, "event", G_CALLBACK (touch_event_cb), self);
  gtk_widget_add_controller (GTK_WIDGET (self), legacy);
}

static void
add_child (GtkBuildable *buildable,
           GtkBuilder   *builder,
           GObject      *child,
           const char   *type)
{
  if (GTK_IS_WIDGET (child) && !type)
    priel_context_bin_set_child (PRIEL_CONTEXT_BIN (buildable), GTK_WIDGET (child));
  else
    parent_buildable_iface->add_child (buildable, builder, child, type);
}

static void
priel_context_bin_buildable_init (GtkBuildableIface *iface)
{
  parent_buildable_iface = g_type_interface_peek_parent (iface);
  iface->add_child = add_child;
}

/* ---- public API ---- */

/**
 * priel_context_bin_new:
 *
 * Creates a bin without a menu.
 *
 * Returns: (transfer floating): the new bin
 */
GtkWidget *
priel_context_bin_new (void)
{
  return g_object_new (PRIEL_TYPE_CONTEXT_BIN, NULL);
}

/**
 * priel_context_bin_get_child:
 * @self: a context bin
 *
 * Gets the row's content.
 *
 * Returns: (transfer none) (nullable): the child
 */
GtkWidget *
priel_context_bin_get_child (PrielContextBin *self)
{
  g_return_val_if_fail (PRIEL_IS_CONTEXT_BIN (self), NULL);

  return gtk_popover_bin_get_child (GTK_POPOVER_BIN (self->inner));
}

/**
 * priel_context_bin_set_child:
 * @self: a context bin
 * @child: (nullable): the row's content
 *
 * Sets the row's content.
 */
void
priel_context_bin_set_child (PrielContextBin *self,
                             GtkWidget       *child)
{
  g_return_if_fail (PRIEL_IS_CONTEXT_BIN (self));
  g_return_if_fail (child == NULL || GTK_IS_WIDGET (child));

  if (child == gtk_popover_bin_get_child (GTK_POPOVER_BIN (self->inner)))
    return;

  gtk_popover_bin_set_child (GTK_POPOVER_BIN (self->inner), child);
  sync_sheet_input (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CHILD]);
}

/**
 * priel_context_bin_get_menu_model:
 * @self: a context bin
 *
 * Gets the menu.
 *
 * Returns: (transfer none) (nullable): the menu model
 */
GMenuModel *
priel_context_bin_get_menu_model (PrielContextBin *self)
{
  g_return_val_if_fail (PRIEL_IS_CONTEXT_BIN (self), NULL);

  return self->menu_model;
}

/**
 * priel_context_bin_set_menu_model:
 * @self: a context bin
 * @menu_model: (nullable): the menu
 *
 * Sets the menu.
 */
void
priel_context_bin_set_menu_model (PrielContextBin *self,
                                  GMenuModel      *menu_model)
{
  g_return_if_fail (PRIEL_IS_CONTEXT_BIN (self));
  g_return_if_fail (menu_model == NULL || G_IS_MENU_MODEL (menu_model));

  if (menu_model == self->menu_model)
    return;

  if (menu_model)
    g_object_ref (menu_model);
  if (self->menu_model) {
    g_clear_signal_handler (&self->items_changed_id, self->menu_model);
    g_object_unref (self->menu_model);
  }
  self->menu_model = menu_model;
  if (menu_model)
    self->items_changed_id = g_signal_connect (menu_model, "items-changed", G_CALLBACK (items_changed_cb), self);

  model_changed (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_MENU_MODEL]);
}

/**
 * priel_context_bin_popup:
 * @self: a context bin
 *
 * Opens the menu at the bottom start corner, as the keyboard does.
 *
 * With [property@Priel.ContextBin:sheet] it opens as a sheet if the last press in the row was that of a
 * finger.
 *
 * Does nothing without a menu.
 */
void
priel_context_bin_popup (PrielContextBin *self)
{
  g_return_if_fail (PRIEL_IS_CONTEXT_BIN (self));

  if (has_menu (self))
    popup_menu (self);
}

/**
 * priel_context_bin_popdown:
 * @self: a context bin
 *
 * Closes the menu.
 *
 * Does nothing when it is closed.
 */
void
priel_context_bin_popdown (PrielContextBin *self)
{
  g_return_if_fail (PRIEL_IS_CONTEXT_BIN (self));

  if (self->popover)
    gtk_popover_bin_popdown (GTK_POPOVER_BIN (self->inner));
  if (self->sheet)
    adw_dialog_close (self->sheet);
}

/**
 * priel_context_bin_get_sheet:
 * @self: a context bin
 *
 * Gets whether a long press opens the menu as a sheet.
 *
 * Returns: whether it is a sheet
 */
gboolean
priel_context_bin_get_sheet (PrielContextBin *self)
{
  g_return_val_if_fail (PRIEL_IS_CONTEXT_BIN (self), FALSE);

  return self->use_sheet;
}

/**
 * priel_context_bin_set_sheet:
 * @self: a context bin
 * @sheet: whether a long press opens the menu as a sheet
 *
 * Sets whether a long press opens the menu as a sheet.
 */
void
priel_context_bin_set_sheet (PrielContextBin *self,
                             gboolean         sheet)
{
  g_return_if_fail (PRIEL_IS_CONTEXT_BIN (self));

  sheet = !!sheet;
  if (sheet == self->use_sheet)
    return;

  self->use_sheet = sheet;
  sync_sheet_input (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_SHEET]);
}

/**
 * priel_context_bin_get_sheet_title:
 * @self: a context bin
 *
 * Gets the title of the sheet.
 *
 * Returns: (nullable): the title
 */
const char *
priel_context_bin_get_sheet_title (PrielContextBin *self)
{
  g_return_val_if_fail (PRIEL_IS_CONTEXT_BIN (self), NULL);

  return self->sheet_title;
}

/**
 * priel_context_bin_set_sheet_title:
 * @self: a context bin
 * @title: (nullable): the title
 *
 * Sets the title of the sheet.
 */
void
priel_context_bin_set_sheet_title (PrielContextBin *self,
                                   const char      *title)
{
  g_return_if_fail (PRIEL_IS_CONTEXT_BIN (self));

  if (g_set_str (&self->sheet_title, title))
    g_object_notify_by_pspec (G_OBJECT (self), props[PROP_SHEET_TITLE]);
}

/**
 * priel_context_bin_add_action_group:
 * @self: a context bin
 * @prefix: the prefix that the group's actions have in the menu
 * @group: the actions
 *
 * Gives the row a group of actions that the menu finds in both forms.
 *
 * For the popover and for the widgets in the row it does what
 * [method@Gtk.Widget.insert_action_group] does. A second group with the same prefix takes the place of
 * the first.
 */
void
priel_context_bin_add_action_group (PrielContextBin *self,
                                    const char      *prefix,
                                    GActionGroup    *group)
{
  g_return_if_fail (PRIEL_IS_CONTEXT_BIN (self));
  g_return_if_fail (prefix != NULL);
  g_return_if_fail (G_IS_ACTION_GROUP (group));

  gtk_widget_insert_action_group (GTK_WIDGET (self), prefix, group);
  g_hash_table_replace (self->groups, g_strdup (prefix), g_object_ref (group));
  if (self->sheet)
    priel_menu_sheet_add_action_group (PRIEL_MENU_SHEET (self->sheet), prefix, group);
}

/* ---- the test seam ---- */

GtkWidget *
priel_context_bin_get_inner (PrielContextBin *self)
{
  return self->inner;
}

GtkWidget *
priel_context_bin_get_popover (PrielContextBin *self)
{
  return self->popover;
}

GtkWidget *
priel_context_bin_get_host (PrielContextBin *self)
{
  return self->host;
}

gboolean
priel_context_bin_get_last_touch (PrielContextBin *self)
{
  return self->last_touch;
}

guint
priel_context_bin_get_haptic_count (PrielContextBin *self)
{
  return self->haptic_count;
}

AdwDialog *
priel_context_bin_get_sheet_dialog (PrielContextBin *self)
{
  return self->sheet;
}
