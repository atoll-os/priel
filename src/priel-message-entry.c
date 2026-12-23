/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-message-entry-private.h"

#include <math.h>

#include "priel-stylesheet-private.h"

#define _(s) g_dgettext ("priel", s)

/* The minimum height of a GtkEntry and of a circular button (docs/design/composer.md,
 * "Geometry"). */
#define ENTRY_HEIGHT 34
#define SIDE_INSET 6

/**
 * PrielMessageEntry:
 *
 * A multi-line text field that is one line high when empty and grows with its text.
 *
 * The field grows up to [property@Priel.MessageEntry:max-lines] lines and scrolls after that. It
 * draws [property@Priel.MessageEntry:hint] while it is empty and emits
 * [signal@Priel.MessageEntry::submit] on Enter. Shift+Enter and Ctrl+Enter break the line. The
 * entry never clears itself: the host clears it once it has taken the message.
 *
 * # CSS nodes
 *
 * ```
 * message-entry
 * ├── scrolledwindow.undershoot-top.undershoot-bottom
 * │   └── textview.inline
 * ╰── label.hint.dimmed
 * ```
 *
 * # Accessibility
 *
 * The text view keeps its `GTK_ACCESSIBLE_ROLE_TEXT_BOX` role and is named "Message". The hint
 * is exposed as the text view's placeholder and is hidden from assistive technology as a label.
 */

struct _PrielMessageEntry
{
  GtkWidget parent_instance;

  GtkWidget *scrolled;
  GtkWidget *text_view;
  GtkWidget *hint;

  guint    min_lines;
  guint    max_lines;
  int      line;
  int      inset;
  gboolean preedit;
  guint    idle_id;

  GtkSettings *settings;
  gulong       settings_handlers[2];
};

enum {
  PROP_0,
  PROP_TEXT,
  PROP_HINT,
  PROP_MIN_LINES,
  PROP_MAX_LINES,
  PROP_ACCEPTS_TAB,
  PROP_EDITABLE,
  PROP_BUFFER,
  N_PROPS
};

enum {
  SIGNAL_SUBMIT,
  SIGNAL_CHANGED,
  N_SIGNALS
};

static GParamSpec *props[N_PROPS];
static guint       signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE (PrielMessageEntry, priel_message_entry, GTK_TYPE_WIDGET)

/* ---- the pure rules ---- */

PrielMessageEntryKeyAction
priel_message_entry_key_action (guint           keyval,
                                GdkModifierType state)
{
  if (keyval != GDK_KEY_Return && keyval != GDK_KEY_KP_Enter && keyval != GDK_KEY_ISO_Enter)
    return PRIEL_MESSAGE_ENTRY_KEY_PASS;
  if (state & (GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK))
    return PRIEL_MESSAGE_ENTRY_KEY_PASS;
  if (state & (GDK_SHIFT_MASK | GDK_CONTROL_MASK))
    return PRIEL_MESSAGE_ENTRY_KEY_NEWLINE;
  return PRIEL_MESSAGE_ENTRY_KEY_SUBMIT;
}

const char *
priel_message_entry_submittable_text (const char *text)
{
  if (!text)
    return NULL;

  for (const char *p = text; *p; p = g_utf8_next_char (p)) {
    if (!g_unichar_isspace (g_utf8_get_char (p)))
      return text;
  }
  return NULL;
}

void
priel_message_entry_height_range (int   line,
                                  guint min_lines,
                                  guint max_lines,
                                  int  *inset,
                                  int  *floor_height,
                                  int  *cap_height)
{
  int in = MAX (SIDE_INSET, (ENTRY_HEIGHT - line + 1) / 2);
  /* As many lines as an int can hold: G_MAXUINT is the way to ask for no limit. */
  guint most = (guint) ((G_MAXINT - 2 * in) / MAX (1, line));
  int   lo = (int) CLAMP (min_lines, 1, most);
  int   hi = MAX (lo, (int) MIN (max_lines, most));

  if (ENTRY_HEIGHT - line < 0)
    in = SIDE_INSET;
  if (inset)
    *inset = in;
  if (floor_height)
    *floor_height = lo * line + 2 * in;
  if (cap_height)
    *cap_height = hi * line + 2 * in;
}

/* ---- state ---- */

static GtkTextBuffer *
buffer_of (PrielMessageEntry *self)
{
  return gtk_text_view_get_buffer (GTK_TEXT_VIEW (self->text_view));
}

static void
sync_hint (PrielMessageEntry *self)
{
  const char *hint = gtk_label_get_text (GTK_LABEL (self->hint));
  gboolean    empty = gtk_text_buffer_get_char_count (buffer_of (self)) == 0 && !self->preedit;

  gtk_widget_set_visible (self->hint, empty && hint && *hint);
}

static void
sync_placeholder (PrielMessageEntry *self)
{
  const char *hint = gtk_label_get_text (GTK_LABEL (self->hint));

  if (hint && *hint && g_strcmp0 (hint, _ ("Message")) != 0)
    gtk_accessible_update_property (GTK_ACCESSIBLE (self->text_view), GTK_ACCESSIBLE_PROPERTY_PLACEHOLDER, hint, -1);
  else
    gtk_accessible_reset_property (GTK_ACCESSIBLE (self->text_view), GTK_ACCESSIBLE_PROPERTY_PLACEHOLDER);
}

/* The line height the text view will give a line, asked of Pango, rounded to the nearest pixel as the text view does: GtkTextView's own
 * gtk_text_view_get_line_yrange() would start its layout validation before the text is allocated. */
static int
measure_line (PrielMessageEntry *self)
{
  g_autoptr (PangoLayout) layout = gtk_widget_create_pango_layout (self->text_view, "Mg");
  PangoRectangle logical;

  pango_layout_get_extents (layout, NULL, &logical);
  return PANGO_PIXELS (logical.height);
}

static void
update_metrics (PrielMessageEntry *self)
{
  int line = measure_line (self);
  int inset, floor_height, cap_height;

  if (line <= 0)
    return;

  priel_message_entry_height_range (line, self->min_lines, self->max_lines, &inset, &floor_height, &cap_height);
  self->line = line;
  self->inset = inset;

  gtk_text_view_set_top_margin (GTK_TEXT_VIEW (self->text_view), inset);
  gtk_text_view_set_bottom_margin (GTK_TEXT_VIEW (self->text_view), inset);
  gtk_text_view_set_left_margin (GTK_TEXT_VIEW (self->text_view), SIDE_INSET);
  gtk_text_view_set_right_margin (GTK_TEXT_VIEW (self->text_view), SIDE_INSET);
  /* The new floor may be above the old cap. */
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (self->scrolled), -1);
  gtk_scrolled_window_set_min_content_height (GTK_SCROLLED_WINDOW (self->scrolled), floor_height);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (self->scrolled), cap_height);
  gtk_widget_set_margin_top (self->hint, inset);
  gtk_widget_set_margin_start (self->hint, SIDE_INSET);
  gtk_widget_set_margin_end (self->hint, SIDE_INSET);
  gtk_widget_queue_resize (self->text_view);
}

static gboolean
idle_metrics_cb (gpointer data)
{
  PrielMessageEntry *self = data;

  self->idle_id = 0;
  update_metrics (self);
  return G_SOURCE_REMOVE;
}

static void
settings_changed_cb (GObject *settings G_GNUC_UNUSED,
                     GParamSpec *pspec G_GNUC_UNUSED,
                     gpointer          data)
{
  update_metrics (data);
}

static void
buffer_changed_cb (GtkTextBuffer *buffer G_GNUC_UNUSED,
                   PrielMessageEntry    *self)
{
  sync_hint (self);
  g_signal_emit (self, signals[SIGNAL_CHANGED], 0);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_TEXT]);
}

static void
preedit_changed_cb (GtkTextView *view  G_GNUC_UNUSED,
                    const char        *preedit,
                    PrielMessageEntry *self)
{
  self->preedit = preedit && *preedit;
  sync_hint (self);
}

/* ---- keys ---- */

gboolean
priel_message_entry_submit (PrielMessageEntry *self)
{
  g_autofree char *text = priel_message_entry_get_text (self);

  if (!priel_message_entry_submittable_text (text))
    return FALSE;

  g_signal_emit (self, signals[SIGNAL_SUBMIT], 0, text);
  return TRUE;
}

gboolean
priel_message_entry_handle_key (PrielMessageEntry *self,
                                guint              keyval,
                                GdkModifierType    state,
                                GdkEvent          *event)
{
  GtkTextView *view = GTK_TEXT_VIEW (self->text_view);

  if (!gtk_widget_is_sensitive (GTK_WIDGET (self)) || !gtk_text_view_get_editable (view))
    return FALSE;

  switch (priel_message_entry_key_action (keyval, state)) {
  case PRIEL_MESSAGE_ENTRY_KEY_PASS:
    return FALSE;
  case PRIEL_MESSAGE_ENTRY_KEY_NEWLINE:
    if (event && gtk_text_view_im_context_filter_keypress (view, event))
      return TRUE;
    {
      GtkTextBuffer *buffer = gtk_text_view_get_buffer (view);

      gtk_text_buffer_begin_user_action (buffer);
      gtk_text_buffer_delete_selection (buffer, TRUE, TRUE);
      gtk_text_buffer_insert_interactive_at_cursor (buffer, "\n", 1, TRUE);
      gtk_text_buffer_end_user_action (buffer);
      gtk_text_view_scroll_mark_onscreen (view, gtk_text_buffer_get_insert (buffer));
    }
    return TRUE;
  case PRIEL_MESSAGE_ENTRY_KEY_SUBMIT:
    if (event && gtk_text_view_im_context_filter_keypress (view, event))
      return TRUE;
    priel_message_entry_submit (self);
    return TRUE;
  }
  return FALSE;
}

static gboolean
key_pressed_cb (GtkEventControllerKey *controller,
                guint                  keyval,
                guint keycode          G_GNUC_UNUSED,
                GdkModifierType        state,
                gpointer               data)
{
  return priel_message_entry_handle_key (data, keyval, state,
                                         gtk_event_controller_get_current_event (GTK_EVENT_CONTROLLER (controller)));
}

/* ---- GtkWidget ---- */

static void
measure (GtkWidget     *widget,
         GtkOrientation orientation,
         int            for_size,
         int           *minimum,
         int           *natural,
         int           *minimum_baseline,
         int           *natural_baseline)
{
  PrielMessageEntry *self = PRIEL_MESSAGE_ENTRY (widget);

  gtk_widget_measure (self->scrolled, orientation, for_size, minimum, natural, NULL, NULL);
  if (minimum_baseline)
    *minimum_baseline = -1;
  if (natural_baseline)
    *natural_baseline = -1;
}

static void
size_allocate (GtkWidget   *widget,
               int          width,
               int          height,
               int baseline G_GNUC_UNUSED)
{
  PrielMessageEntry *self = PRIEL_MESSAGE_ENTRY (widget);

  gtk_widget_allocate (self->scrolled, width, height, -1, NULL);
  if (gtk_widget_should_layout (self->hint)) {
    int hint_height = 0;

    gtk_widget_measure (self->hint, GTK_ORIENTATION_VERTICAL, width, NULL, &hint_height, NULL, NULL);
    gtk_widget_allocate (self->hint, width, MIN (hint_height, height), -1, NULL);
  }

  if (!self->idle_id && measure_line (self) != self->line)
    self->idle_id = g_idle_add (idle_metrics_cb, self);
}

static gboolean
grab_focus (GtkWidget *widget)
{
  return gtk_widget_grab_focus (PRIEL_MESSAGE_ENTRY (widget)->text_view);
}

static void
root (GtkWidget *widget)
{
  PrielMessageEntry *self = PRIEL_MESSAGE_ENTRY (widget);

  GTK_WIDGET_CLASS (priel_message_entry_parent_class)->root (widget);

  priel_stylesheet_add (gtk_widget_get_display (widget), "composer");

  if (!self->settings) {
    self->settings = g_object_ref (gtk_widget_get_settings (widget));
    self->settings_handlers[0] = g_signal_connect (self->settings, "notify::gtk-xft-dpi", G_CALLBACK (settings_changed_cb), self);
    self->settings_handlers[1] = g_signal_connect (self->settings, "notify::gtk-font-name", G_CALLBACK (settings_changed_cb), self);
  }
  update_metrics (self);
}

static void
unroot (GtkWidget *widget)
{
  PrielMessageEntry *self = PRIEL_MESSAGE_ENTRY (widget);

  if (self->settings) {
    g_clear_signal_handler (&self->settings_handlers[0], self->settings);
    g_clear_signal_handler (&self->settings_handlers[1], self->settings);
    g_clear_object (&self->settings);
  }

  GTK_WIDGET_CLASS (priel_message_entry_parent_class)->unroot (widget);
}

/* ---- GObject ---- */

static void
dispose (GObject *object)
{
  PrielMessageEntry *self = PRIEL_MESSAGE_ENTRY (object);

  g_clear_handle_id (&self->idle_id, g_source_remove);
  g_clear_pointer (&self->scrolled, gtk_widget_unparent);
  g_clear_pointer (&self->hint, gtk_widget_unparent);
  self->text_view = NULL;

  G_OBJECT_CLASS (priel_message_entry_parent_class)->dispose (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielMessageEntry *self = PRIEL_MESSAGE_ENTRY (object);

  switch (prop_id) {
  case PROP_TEXT:
    g_value_take_string (value, priel_message_entry_get_text (self));
    break;
  case PROP_HINT:
    g_value_set_string (value, priel_message_entry_get_hint (self));
    break;
  case PROP_MIN_LINES:
    g_value_set_uint (value, self->min_lines);
    break;
  case PROP_MAX_LINES:
    g_value_set_uint (value, self->max_lines);
    break;
  case PROP_ACCEPTS_TAB:
    g_value_set_boolean (value, priel_message_entry_get_accepts_tab (self));
    break;
  case PROP_EDITABLE:
    g_value_set_boolean (value, priel_message_entry_get_editable (self));
    break;
  case PROP_BUFFER:
    g_value_set_object (value, priel_message_entry_get_buffer (self));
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
  PrielMessageEntry *self = PRIEL_MESSAGE_ENTRY (object);

  switch (prop_id) {
  case PROP_TEXT:
    priel_message_entry_set_text (self, g_value_get_string (value));
    break;
  case PROP_HINT:
    priel_message_entry_set_hint (self, g_value_get_string (value));
    break;
  case PROP_MIN_LINES:
    priel_message_entry_set_min_lines (self, g_value_get_uint (value));
    break;
  case PROP_MAX_LINES:
    priel_message_entry_set_max_lines (self, g_value_get_uint (value));
    break;
  case PROP_ACCEPTS_TAB:
    priel_message_entry_set_accepts_tab (self, g_value_get_boolean (value));
    break;
  case PROP_EDITABLE:
    priel_message_entry_set_editable (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_message_entry_class_init (PrielMessageEntryClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  widget_class->measure = measure;
  widget_class->size_allocate = size_allocate;
  widget_class->grab_focus = grab_focus;
  widget_class->root = root;
  widget_class->unroot = unroot;

  /**
   * PrielMessageEntry:text:
   *
   * The text of the field.
   */
  props[PROP_TEXT] = g_param_spec_string ("text", NULL, NULL, "",
                                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMessageEntry:hint:
   *
   * The hint drawn while the field is empty. It is "Message" by default and may be empty.
   */
  props[PROP_HINT] = g_param_spec_string ("hint", NULL, NULL, NULL,
                                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMessageEntry:min-lines:
   *
   * The number of lines of the field's minimum height. At least 1.
   */
  props[PROP_MIN_LINES] = g_param_spec_uint ("min-lines", NULL, NULL, 1, G_MAXUINT, 1,
                                             G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMessageEntry:max-lines:
   *
   * The number of lines after which the field scrolls. At least 1; it counts as
   * [property@Priel.MessageEntry:min-lines] when it is smaller.
   */
  props[PROP_MAX_LINES] = g_param_spec_uint ("max-lines", NULL, NULL, 1, G_MAXUINT, 5,
                                             G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMessageEntry:accepts-tab:
   *
   * Whether Tab inserts a tab. `FALSE` by default: Tab leaves the field.
   */
  props[PROP_ACCEPTS_TAB] = g_param_spec_boolean ("accepts-tab", NULL, NULL, FALSE,
                                                  G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMessageEntry:editable:
   *
   * Whether the text can be changed. `TRUE` by default. A read-only field keeps its text and its
   * colours, unlike an insensitive one, and Enter does not submit from it.
   */
  props[PROP_EDITABLE] = g_param_spec_boolean ("editable", NULL, NULL, TRUE,
                                               G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielMessageEntry:buffer:
   *
   * The text buffer, for what the field's own API does not cover: the cursor, inserting at it,
   * tags. Changing it emits [signal@Priel.MessageEntry::changed] as typing does.
   */
  props[PROP_BUFFER] = g_param_spec_object ("buffer", NULL, NULL, GTK_TYPE_TEXT_BUFFER,
                                            G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  /**
   * PrielMessageEntry::submit:
   * @self: the entry
   * @text: the text, untrimmed
   *
   * Emitted on Enter when the text has a character that is not whitespace. The entry does not
   * clear itself.
   */
  signals[SIGNAL_SUBMIT] = g_signal_new ("submit", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                         NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);

  /**
   * PrielMessageEntry::changed:
   * @self: the entry
   *
   * Emitted when the text changed.
   */
  signals[SIGNAL_CHANGED] = g_signal_new ("changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                          NULL, NULL, NULL, G_TYPE_NONE, 0);

  gtk_widget_class_set_css_name (widget_class, "message-entry");
}

static void
priel_message_entry_init (PrielMessageEntry *self)
{
  GtkEventController *keys;

  self->min_lines = 1;
  self->max_lines = 5;

  self->text_view = gtk_text_view_new ();
  gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (self->text_view), GTK_WRAP_WORD_CHAR);
  gtk_text_view_set_accepts_tab (GTK_TEXT_VIEW (self->text_view), FALSE);
  gtk_widget_add_css_class (self->text_view, "inline");
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->text_view), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Message"), -1);

  self->scrolled = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (self->scrolled), GTK_POLICY_NEVER, GTK_POLICY_EXTERNAL);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (self->scrolled), TRUE);
  gtk_widget_add_css_class (self->scrolled, "undershoot-top");
  gtk_widget_add_css_class (self->scrolled, "undershoot-bottom");
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (self->scrolled), self->text_view);
  gtk_widget_set_parent (self->scrolled, GTK_WIDGET (self));

  self->hint = gtk_label_new (_ ("Message"));
  gtk_label_set_xalign (GTK_LABEL (self->hint), 0);
  gtk_label_set_ellipsize (GTK_LABEL (self->hint), PANGO_ELLIPSIZE_END);
  gtk_widget_set_valign (self->hint, GTK_ALIGN_START);
  gtk_widget_set_can_target (self->hint, FALSE);
  gtk_widget_add_css_class (self->hint, "hint");
  gtk_widget_add_css_class (self->hint, "dimmed");
  gtk_accessible_update_state (GTK_ACCESSIBLE (self->hint), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
  gtk_widget_set_parent (self->hint, GTK_WIDGET (self));

  keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect (keys, "key-pressed", G_CALLBACK (key_pressed_cb), self);
  gtk_widget_add_controller (self->text_view, keys);

  /* The app may keep the buffer longer than the entry. */
  g_signal_connect_object (buffer_of (self), "changed", G_CALLBACK (buffer_changed_cb), self, G_CONNECT_DEFAULT);
  g_signal_connect (self->text_view, "preedit-changed", G_CALLBACK (preedit_changed_cb), self);

  update_metrics (self);
  sync_hint (self);
}

/* ---- public API ---- */

/**
 * priel_message_entry_new:
 *
 * Creates a new `PrielMessageEntry`.
 *
 * Returns: (transfer floating): the new entry
 */
GtkWidget *
priel_message_entry_new (void)
{
  return g_object_new (PRIEL_TYPE_MESSAGE_ENTRY, NULL);
}

/**
 * priel_message_entry_get_text:
 * @self: a message entry
 *
 * Returns: (transfer full): the text
 */
char *
priel_message_entry_get_text (PrielMessageEntry *self)
{
  GtkTextIter start, end;

  g_return_val_if_fail (PRIEL_IS_MESSAGE_ENTRY (self), NULL);

  gtk_text_buffer_get_bounds (buffer_of (self), &start, &end);
  return gtk_text_buffer_get_text (buffer_of (self), &start, &end, TRUE);
}

/**
 * priel_message_entry_set_text:
 * @self: a message entry
 * @text: (nullable): the new text
 *
 * Replaces the text.
 */
void
priel_message_entry_set_text (PrielMessageEntry *self,
                              const char        *text)
{
  g_return_if_fail (PRIEL_IS_MESSAGE_ENTRY (self));

  gtk_text_buffer_set_text (buffer_of (self), text ? text : "", -1);
}

/**
 * priel_message_entry_get_hint:
 * @self: a message entry
 *
 * Returns: (transfer none): the hint, empty for none
 */
const char *
priel_message_entry_get_hint (PrielMessageEntry *self)
{
  g_return_val_if_fail (PRIEL_IS_MESSAGE_ENTRY (self), NULL);

  return gtk_label_get_text (GTK_LABEL (self->hint));
}

/**
 * priel_message_entry_set_hint:
 * @self: a message entry
 * @hint: (nullable): the hint, `NULL` or empty for none
 *
 * Sets the hint drawn while the field is empty.
 */
void
priel_message_entry_set_hint (PrielMessageEntry *self,
                              const char        *hint)
{
  g_return_if_fail (PRIEL_IS_MESSAGE_ENTRY (self));

  if (g_strcmp0 (gtk_label_get_text (GTK_LABEL (self->hint)), hint ? hint : "") == 0)
    return;

  gtk_label_set_label (GTK_LABEL (self->hint), hint ? hint : "");
  sync_hint (self);
  sync_placeholder (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_HINT]);
}

/**
 * priel_message_entry_get_min_lines:
 * @self: a message entry
 *
 * Returns: the minimum number of lines
 */
guint
priel_message_entry_get_min_lines (PrielMessageEntry *self)
{
  g_return_val_if_fail (PRIEL_IS_MESSAGE_ENTRY (self), 1);

  return self->min_lines;
}

/**
 * priel_message_entry_set_min_lines:
 * @self: a message entry
 * @min_lines: the minimum number of lines, at least 1
 *
 * Sets the number of lines of the minimum height.
 */
void
priel_message_entry_set_min_lines (PrielMessageEntry *self,
                                   guint              min_lines)
{
  g_return_if_fail (PRIEL_IS_MESSAGE_ENTRY (self));

  min_lines = MAX (1, min_lines);
  if (self->min_lines == min_lines)
    return;
  self->min_lines = min_lines;
  update_metrics (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_MIN_LINES]);
}

/**
 * priel_message_entry_get_max_lines:
 * @self: a message entry
 *
 * Returns: the number of lines after which the field scrolls
 */
guint
priel_message_entry_get_max_lines (PrielMessageEntry *self)
{
  g_return_val_if_fail (PRIEL_IS_MESSAGE_ENTRY (self), 5);

  return self->max_lines;
}

/**
 * priel_message_entry_set_max_lines:
 * @self: a message entry
 * @max_lines: the number of lines, at least 1
 *
 * Sets the number of lines after which the field scrolls.
 */
void
priel_message_entry_set_max_lines (PrielMessageEntry *self,
                                   guint              max_lines)
{
  g_return_if_fail (PRIEL_IS_MESSAGE_ENTRY (self));

  max_lines = MAX (1, max_lines);
  if (self->max_lines == max_lines)
    return;
  self->max_lines = max_lines;
  update_metrics (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_MAX_LINES]);
}

/**
 * priel_message_entry_get_accepts_tab:
 * @self: a message entry
 *
 * Returns: whether Tab inserts a tab
 */
gboolean
priel_message_entry_get_accepts_tab (PrielMessageEntry *self)
{
  g_return_val_if_fail (PRIEL_IS_MESSAGE_ENTRY (self), FALSE);

  return gtk_text_view_get_accepts_tab (GTK_TEXT_VIEW (self->text_view));
}

/**
 * priel_message_entry_set_accepts_tab:
 * @self: a message entry
 * @accepts_tab: whether Tab inserts a tab
 *
 * Sets whether Tab inserts a tab. The default is `FALSE`.
 */
void
priel_message_entry_set_accepts_tab (PrielMessageEntry *self,
                                     gboolean           accepts_tab)
{
  g_return_if_fail (PRIEL_IS_MESSAGE_ENTRY (self));

  if (gtk_text_view_get_accepts_tab (GTK_TEXT_VIEW (self->text_view)) == accepts_tab)
    return;
  gtk_text_view_set_accepts_tab (GTK_TEXT_VIEW (self->text_view), accepts_tab);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_ACCEPTS_TAB]);
}

/**
 * priel_message_entry_get_editable:
 * @self: a message entry
 *
 * Returns: whether the text can be changed
 */
gboolean
priel_message_entry_get_editable (PrielMessageEntry *self)
{
  g_return_val_if_fail (PRIEL_IS_MESSAGE_ENTRY (self), FALSE);

  return gtk_text_view_get_editable (GTK_TEXT_VIEW (self->text_view));
}

/**
 * priel_message_entry_set_editable:
 * @self: a message entry
 * @editable: whether the text can be changed
 *
 * Sets whether the text can be changed. The default is `TRUE`.
 */
void
priel_message_entry_set_editable (PrielMessageEntry *self,
                                  gboolean           editable)
{
  g_return_if_fail (PRIEL_IS_MESSAGE_ENTRY (self));

  editable = !!editable;
  if (gtk_text_view_get_editable (GTK_TEXT_VIEW (self->text_view)) == editable)
    return;
  gtk_text_view_set_editable (GTK_TEXT_VIEW (self->text_view), editable);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_EDITABLE]);
}

/**
 * priel_message_entry_get_buffer:
 * @self: a message entry
 *
 * Returns: (transfer none): the text buffer
 */
GtkTextBuffer *
priel_message_entry_get_buffer (PrielMessageEntry *self)
{
  g_return_val_if_fail (PRIEL_IS_MESSAGE_ENTRY (self), NULL);

  return buffer_of (self);
}

/* ---- the test seam ---- */

GtkWidget *
priel_message_entry_get_text_view (PrielMessageEntry *self)
{
  return self->text_view;
}

GtkWidget *
priel_message_entry_get_scrolled_window (PrielMessageEntry *self)
{
  return self->scrolled;
}

GtkWidget *
priel_message_entry_get_hint_label (PrielMessageEntry *self)
{
  return self->hint;
}

int
priel_message_entry_get_line_height (PrielMessageEntry *self)
{
  return self->line;
}

int
priel_message_entry_get_inset (PrielMessageEntry *self)
{
  return self->inset;
}
