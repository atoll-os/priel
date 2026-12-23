/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-swipe-action.h"

/**
 * PrielSwipeRole:
 * @PRIEL_SWIPE_ROLE_ACCENT: the accent colour, the default
 * @PRIEL_SWIPE_ROLE_DESTRUCTIVE: the destructive colour
 * @PRIEL_SWIPE_ROLE_SUCCESS: the success colour
 * @PRIEL_SWIPE_ROLE_WARNING: the warning colour
 *
 * The colour of the strip that a swipe uncovers.
 */
G_DEFINE_ENUM_TYPE (PrielSwipeRole, priel_swipe_role, G_DEFINE_ENUM_VALUE (PRIEL_SWIPE_ROLE_ACCENT, "accent"), G_DEFINE_ENUM_VALUE (PRIEL_SWIPE_ROLE_DESTRUCTIVE, "destructive"), G_DEFINE_ENUM_VALUE (PRIEL_SWIPE_ROLE_SUCCESS, "success"), G_DEFINE_ENUM_VALUE (PRIEL_SWIPE_ROLE_WARNING, "warning"))

/**
 * PrielSwipeAction:
 *
 * Describes one action of a swipe bin.
 *
 * The action is a `GAction` name with an optional target, which the bin activates when a swipe
 * commits. It is not a widget: one object can serve every row of a list.
 */

struct _PrielSwipeAction
{
  GObject parent_instance;

  char          *title;
  char          *icon_name;
  char          *action_name;
  GVariant      *action_target;
  PrielSwipeRole role;
  gboolean       dismisses;
  gboolean       requires_distance;
  gboolean       enabled;
};

G_DEFINE_FINAL_TYPE (PrielSwipeAction, priel_swipe_action, G_TYPE_OBJECT)

enum {
  PROP_0,
  PROP_TITLE,
  PROP_ICON_NAME,
  PROP_ACTION_NAME,
  PROP_ACTION_TARGET,
  PROP_ROLE,
  PROP_DISMISSES,
  PROP_REQUIRES_DISTANCE,
  PROP_ENABLED,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

static void
set_string (PrielSwipeAction *self,
            char            **field,
            const char       *value,
            int               prop)
{
  if (!g_strcmp0 (*field, value))
    return;

  g_free (*field);
  *field = g_strdup (value);
  g_object_notify_by_pspec (G_OBJECT (self), props[prop]);
}

const char *
priel_swipe_action_get_title (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), NULL);
  return self->title;
}

void
priel_swipe_action_set_title (PrielSwipeAction *self,
                              const char       *title)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));
  set_string (self, &self->title, title, PROP_TITLE);
}

const char *
priel_swipe_action_get_icon_name (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), NULL);
  return self->icon_name;
}

void
priel_swipe_action_set_icon_name (PrielSwipeAction *self,
                                  const char       *icon_name)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));
  set_string (self, &self->icon_name, icon_name, PROP_ICON_NAME);
}

const char *
priel_swipe_action_get_action_name (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), NULL);
  return self->action_name;
}

void
priel_swipe_action_set_action_name (PrielSwipeAction *self,
                                    const char       *action_name)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));
  set_string (self, &self->action_name, action_name, PROP_ACTION_NAME);
}

GVariant *
priel_swipe_action_get_action_target_value (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), NULL);
  return self->action_target;
}

void
priel_swipe_action_set_action_target_value (PrielSwipeAction *self,
                                            GVariant         *action_target)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));

  if (action_target == self->action_target ||
      (action_target && self->action_target && g_variant_equal (action_target, self->action_target)))
    return;

  if (action_target)
    g_variant_ref_sink (action_target);
  if (self->action_target)
    g_variant_unref (self->action_target);
  self->action_target = action_target;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ACTION_TARGET]);
}

void
priel_swipe_action_set_action_target (PrielSwipeAction *self,
                                      const char       *format_string,
                                      ...)
{
  va_list args;

  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));

  if (!format_string) {
    priel_swipe_action_set_action_target_value (self, NULL);
    return;
  }

  va_start (args, format_string);
  priel_swipe_action_set_action_target_value (self, g_variant_new_va (format_string, NULL, &args));
  va_end (args);
}

void
priel_swipe_action_set_detailed_action_name (PrielSwipeAction *self,
                                             const char       *detailed_action_name)
{
  char     *name = NULL;
  GVariant *target = NULL;
  GError   *error = NULL;

  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));

  if (!detailed_action_name) {
    g_object_freeze_notify (G_OBJECT (self));
    priel_swipe_action_set_action_name (self, NULL);
    priel_swipe_action_set_action_target_value (self, NULL);
    g_object_thaw_notify (G_OBJECT (self));
    return;
  }

  if (!g_action_parse_detailed_name (detailed_action_name, &name, &target, &error)) {
    g_critical ("Priel: %s", error->message);
    g_clear_error (&error);
    return;
  }

  g_object_freeze_notify (G_OBJECT (self));
  priel_swipe_action_set_action_name (self, name);
  priel_swipe_action_set_action_target_value (self, target);
  g_object_thaw_notify (G_OBJECT (self));
  g_free (name);
}

PrielSwipeRole
priel_swipe_action_get_role (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), PRIEL_SWIPE_ROLE_ACCENT);
  return self->role;
}

void
priel_swipe_action_set_role (PrielSwipeAction *self,
                             PrielSwipeRole    role)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));

  if (self->role == role)
    return;
  self->role = role;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ROLE]);
}

gboolean
priel_swipe_action_get_dismisses (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), FALSE);
  return self->dismisses;
}

void
priel_swipe_action_set_dismisses (PrielSwipeAction *self,
                                  gboolean          dismisses)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));

  dismisses = !!dismisses;
  if (self->dismisses == dismisses)
    return;
  self->dismisses = dismisses;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_DISMISSES]);
}

gboolean
priel_swipe_action_get_requires_distance (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), FALSE);
  return self->requires_distance;
}

void
priel_swipe_action_set_requires_distance (PrielSwipeAction *self,
                                          gboolean          requires_distance)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));

  requires_distance = !!requires_distance;
  if (self->requires_distance == requires_distance)
    return;
  self->requires_distance = requires_distance;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_REQUIRES_DISTANCE]);
}

gboolean
priel_swipe_action_get_enabled (PrielSwipeAction *self)
{
  g_return_val_if_fail (PRIEL_IS_SWIPE_ACTION (self), FALSE);
  return self->enabled;
}

void
priel_swipe_action_set_enabled (PrielSwipeAction *self,
                                gboolean          enabled)
{
  g_return_if_fail (PRIEL_IS_SWIPE_ACTION (self));

  enabled = !!enabled;
  if (self->enabled == enabled)
    return;
  self->enabled = enabled;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ENABLED]);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielSwipeAction *self = PRIEL_SWIPE_ACTION (object);

  switch (prop_id) {
  case PROP_TITLE:
    g_value_set_string (value, self->title);
    break;
  case PROP_ICON_NAME:
    g_value_set_string (value, self->icon_name);
    break;
  case PROP_ACTION_NAME:
    g_value_set_string (value, self->action_name);
    break;
  case PROP_ACTION_TARGET:
    g_value_set_variant (value, self->action_target);
    break;
  case PROP_ROLE:
    g_value_set_enum (value, self->role);
    break;
  case PROP_DISMISSES:
    g_value_set_boolean (value, self->dismisses);
    break;
  case PROP_REQUIRES_DISTANCE:
    g_value_set_boolean (value, self->requires_distance);
    break;
  case PROP_ENABLED:
    g_value_set_boolean (value, self->enabled);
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
  PrielSwipeAction *self = PRIEL_SWIPE_ACTION (object);

  switch (prop_id) {
  case PROP_TITLE:
    priel_swipe_action_set_title (self, g_value_get_string (value));
    break;
  case PROP_ICON_NAME:
    priel_swipe_action_set_icon_name (self, g_value_get_string (value));
    break;
  case PROP_ACTION_NAME:
    priel_swipe_action_set_action_name (self, g_value_get_string (value));
    break;
  case PROP_ACTION_TARGET:
    priel_swipe_action_set_action_target_value (self, g_value_get_variant (value));
    break;
  case PROP_ROLE:
    priel_swipe_action_set_role (self, g_value_get_enum (value));
    break;
  case PROP_DISMISSES:
    priel_swipe_action_set_dismisses (self, g_value_get_boolean (value));
    break;
  case PROP_REQUIRES_DISTANCE:
    priel_swipe_action_set_requires_distance (self, g_value_get_boolean (value));
    break;
  case PROP_ENABLED:
    priel_swipe_action_set_enabled (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
finalize (GObject *object)
{
  PrielSwipeAction *self = PRIEL_SWIPE_ACTION (object);

  g_free (self->title);
  g_free (self->icon_name);
  g_free (self->action_name);
  g_clear_pointer (&self->action_target, g_variant_unref);

  G_OBJECT_CLASS (priel_swipe_action_parent_class)->finalize (object);
}

static void
priel_swipe_action_class_init (PrielSwipeActionClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->get_property = get_property;
  object_class->set_property = set_property;
  object_class->finalize = finalize;

  /**
   * PrielSwipeAction:title:
   *
   * The label of the menu item and the text of the announcement.
   *
   * An underscore marks the mnemonic, as in every menu label.
   */
  props[PROP_TITLE] = g_param_spec_string ("title", NULL, NULL, NULL,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeAction:icon-name:
   *
   * The symbolic icon in the strip. Without one the strip is colour only.
   */
  props[PROP_ICON_NAME] = g_param_spec_string ("icon-name", NULL, NULL, NULL,
                                               G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeAction:action-name:
   *
   * The `GAction` to activate, looked up from the bin.
   */
  props[PROP_ACTION_NAME] = g_param_spec_string ("action-name", NULL, NULL, NULL,
                                                 G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeAction:action-target:
   *
   * The parameter the action is activated with.
   */
  props[PROP_ACTION_TARGET] = g_param_spec_variant ("action-target", NULL, NULL, G_VARIANT_TYPE_ANY, NULL,
                                                    G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeAction:role:
   *
   * The colour of the strip.
   */
  props[PROP_ROLE] = g_param_spec_enum ("role", NULL, NULL, PRIEL_TYPE_SWIPE_ROLE, PRIEL_SWIPE_ROLE_ACCENT,
                                        G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeAction:dismisses:
   *
   * Whether the action removes the item.
   *
   * A commit then sends the content out and closes the row. Otherwise the content springs back.
   */
  props[PROP_DISMISSES] = g_param_spec_boolean ("dismisses", NULL, NULL, FALSE,
                                                G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeAction:requires-distance:
   *
   * Whether only the distance commits the action, and speed alone does not.
   *
   * A quick flick commits an action after a few pixels, which is what people expect of one they
   * can undo. Set this for an action that reaches somebody else at once and cannot be taken back,
   * such as a call: a thumb that slips must not start it. The swipe then commits only when it is
   * let go of while the strip shows its icon at full strength.
   */
  props[PROP_REQUIRES_DISTANCE] = g_param_spec_boolean ("requires-distance", NULL, NULL, FALSE,
                                                        G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSwipeAction:enabled:
   *
   * Whether the side opens. The app binds it to its action's state.
   */
  props[PROP_ENABLED] = g_param_spec_boolean ("enabled", NULL, NULL, TRUE,
                                              G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);
}

static void
priel_swipe_action_init (PrielSwipeAction *self)
{
  self->enabled = TRUE;
}

/**
 * priel_swipe_action_new:
 *
 * Creates an action that does nothing until it has an action name.
 *
 * Returns: (transfer full): the new action
 */
PrielSwipeAction *
priel_swipe_action_new (void)
{
  return g_object_new (PRIEL_TYPE_SWIPE_ACTION, NULL);
}
