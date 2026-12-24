/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-section-sheet-private.h"

#include "priel-dialog-size-private.h"
#include "priel-pinned-header-private.h"

#define _(s) g_dgettext ("priel", s)

/* docs/design/section-sheet.md, "Geometry". */
#define CONTENT_WIDTH 360
#define KEY_SIZE 48
#define KEY_SPACING 6
#define KEY_MAX_CHARS 15
#define MARGIN_SIDE 12
#define MARGIN_TOP 6
#define MARGIN_BOTTOM 24

/**
 * PrielSectionSheet:
 *
 * The sections of a long list as keys, to go to one of them at once.
 *
 * In a list with a header for each letter the sheet shows the letters. A tap on one closes the sheet
 * and scrolls the list there, with the section's header at the top. The sheet reads the sections from
 * the model of the list in a [class@Priel.PinnedHeader], and follows it while it is open.
 *
 * What a key says comes from [property@Priel.SectionSheet:expression], which is given the first item
 * of the section:
 *
 * ```c
 * GtkExpression *letter = gtk_property_expression_new (MY_TYPE_CONTACT, NULL, "letter");
 *
 * adw_dialog_present (priel_section_sheet_new (pinned_header, letter), button);
 * ```
 *
 * Open it from a button in the list's headers, and from one that the keyboard reaches at any time,
 * such as an item in the window's menu.
 *
 * The title says "Jump To". Set [property@Adw.Dialog:title] for another one.
 *
 * # Accessibility
 *
 * The keys are buttons. The one of the section that the list shows has the focus when the sheet
 * opens. After a choice the focus is on the first row of the section.
 */

struct _PrielSectionSheet
{
  AdwDialog parent_instance;

  GtkWidget         *box;
  PrielPinnedHeader *header;
  GtkExpression     *expression;
  GtkListView       *list;  /* the header's, whose model is watched */
  GListModel        *model; /* the list's, whose sections are watched */
  guint              rebuild_id;

  gpointer chosen; /* the first item of the section to go to once the sheet is closed */
  guint    chosen_position;
};

enum {
  PROP_0,
  PROP_PINNED_HEADER,
  PROP_EXPRESSION,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

G_DEFINE_FINAL_TYPE (PrielSectionSheet, priel_section_sheet, ADW_TYPE_DIALOG)

static GQuark item_quark;
static GQuark position_quark;

static void rebuild (PrielSectionSheet *self);

/* ---- the sections ---- */

static char *
label_of (PrielSectionSheet *self,
          gpointer           item)
{
  GValue value = G_VALUE_INIT;
  char  *label = NULL;

  if (!self->expression)
    return NULL;
  if (gtk_expression_evaluate (self->expression, item, &value)) {
    label = g_value_dup_string (&value);
    g_value_unset (&value);
  }
  return label;
}

/* Where ITEM is now, or the end of the model. It was at POSITION when its key was made. */
static guint
find_item (GListModel *model,
           gpointer    item,
           guint       position)
{
  guint n = g_list_model_get_n_items (model);
  g_autoptr (GObject) there = g_list_model_get_item (model, position);

  if (there == item)
    return position;
  for (guint i = 0; i < n; i++) {
    g_autoptr (GObject) other = g_list_model_get_item (model, i);

    if (other == item)
      return i;
  }
  return n;
}

static void
key_clicked_cb (GtkWidget         *key,
                PrielSectionSheet *self)
{
  g_set_object (&self->chosen, g_object_get_qdata (G_OBJECT (key), item_quark));
  self->chosen_position = GPOINTER_TO_UINT (g_object_get_qdata (G_OBJECT (key), position_quark));

  g_object_ref (self);
  adw_dialog_close (ADW_DIALOG (self));
  /* The app kept the sheet open. What closes it later is not this key. */
  g_clear_object (&self->chosen);
  g_object_unref (self);
}

static GtkWidget *
key_new (PrielSectionSheet *self,
         const char        *text,
         gpointer           item,
         guint              position)
{
  GtkWidget *key = gtk_button_new ();
  GtkWidget *label = gtk_label_new (text);

  /* A key may not be wider than its line: from right to left AdwWrapBox then puts it out of sight. */
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_label_set_max_width_chars (GTK_LABEL (label), KEY_MAX_CHARS);
  gtk_button_set_child (GTK_BUTTON (key), label);
  gtk_widget_set_size_request (key, KEY_SIZE, KEY_SIZE);
  g_object_set_qdata_full (G_OBJECT (key), item_quark, g_object_ref (item), g_object_unref);
  g_object_set_qdata (G_OBJECT (key), position_quark, GUINT_TO_POINTER (position));
  g_signal_connect_object (key, "clicked", G_CALLBACK (key_clicked_cb), self, 0);

  return key;
}

/* The key of the section that is at the top of the list, or the first one. */
static GtkWidget *
current_key (PrielSectionSheet *self)
{
  GtkWidget *current = gtk_widget_get_first_child (self->box);
  guint      start;

  if (!self->header || !priel_pinned_header_get_pinned (self->header, &start, NULL, NULL, NULL))
    return current;
  for (GtkWidget *key = current; key; key = gtk_widget_get_next_sibling (key)) {
    if (GPOINTER_TO_UINT (g_object_get_qdata (G_OBJECT (key), position_quark)) > start)
      break;
    current = key;
  }
  return current;
}

static void
rebuild_cb (gpointer data)
{
  PrielSectionSheet *self = data;

  self->rebuild_id = 0;
  rebuild (self);
}

/* A model that is being filled says so many times in a row. */
static void
queue_rebuild (PrielSectionSheet *self)
{
  if (!self->rebuild_id)
    self->rebuild_id = g_idle_add_once (rebuild_cb, self);
}

/* Connects to what the sections come from. The header may get another list, and the list another
 * model, while the sheet is open. */
static void
watch (PrielSectionSheet *self)
{
  GtkListView *list = self->header ? priel_pinned_header_get_child (self->header) : NULL;
  GListModel  *model = list ? G_LIST_MODEL (gtk_list_view_get_model (list)) : NULL;

  if (list != self->list) {
    if (self->list)
      g_signal_handlers_disconnect_by_data (self->list, self);
    g_set_object (&self->list, list);
    if (list)
      g_signal_connect_swapped (list, "notify::model", G_CALLBACK (queue_rebuild), self);
  }
  if (model != self->model) {
    if (self->model)
      g_signal_handlers_disconnect_by_data (self->model, self);
    g_set_object (&self->model, model);
    if (model) {
      g_signal_connect_swapped (model, "items-changed", G_CALLBACK (queue_rebuild), self);
      if (GTK_IS_SECTION_MODEL (model))
        g_signal_connect_swapped (model, "sections-changed", G_CALLBACK (queue_rebuild), self);
    }
  }
}

static void
rebuild (PrielSectionSheet *self)
{
  GtkRoot   *root = gtk_widget_get_root (GTK_WIDGET (self));
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;
  GtkWidget *key;
  gpointer   focused = NULL;
  guint      n;

  g_clear_handle_id (&self->rebuild_id, g_source_remove);
  watch (self);

  if (focus && gtk_widget_get_parent (focus) == self->box)
    focused = g_object_ref (g_object_get_qdata (G_OBJECT (focus), item_quark));
  adw_wrap_box_remove_all (ADW_WRAP_BOX (self->box));

  n = self->model && GTK_IS_SECTION_MODEL (self->model) ? g_list_model_get_n_items (self->model) : 0;
  for (guint start = 0, end = 0; start < n; start = end) {
    g_autoptr (GObject) item = g_list_model_get_item (self->model, start);
    g_autofree char *label = label_of (self, item);

    gtk_section_model_get_section (GTK_SECTION_MODEL (self->model), start, &start, &end);
    if (label && *label)
      adw_wrap_box_append (ADW_WRAP_BOX (self->box), key_new (self, label, item, start));
  }

  key = current_key (self);
  if (focused) {
    for (GtkWidget *k = gtk_widget_get_first_child (self->box); k; k = gtk_widget_get_next_sibling (k)) {
      if (g_object_get_qdata (G_OBJECT (k), item_quark) == focused)
        key = k;
    }
    if (key)
      gtk_widget_grab_focus (key);
    g_object_unref (focused);
  } else if (!root) {
    adw_dialog_set_focus (ADW_DIALOG (self), key);
  }
}

/* ---- GObject, GtkWidget, AdwDialog ---- */

static void
root (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_section_sheet_parent_class)->root (widget);

  /* The list may have been scrolled since the sheet was made. */
  adw_dialog_set_focus (ADW_DIALOG (widget), current_key (PRIEL_SECTION_SHEET (widget)));
}

static void
closed (AdwDialog *dialog)
{
  PrielSectionSheet *self = PRIEL_SECTION_SHEET (dialog);
  g_autoptr (GObject) chosen = g_steal_pointer (&self->chosen);

  if (ADW_DIALOG_CLASS (priel_section_sheet_parent_class)->closed)
    ADW_DIALOG_CLASS (priel_section_sheet_parent_class)->closed (dialog);

  if (chosen) {
    guint position;

    watch (self);
    position = self->model ? find_item (self->model, chosen, self->chosen_position) : 0;
    if (self->model && position < g_list_model_get_n_items (self->model)) {
      /* The focus first: it brings the row into view, and the jump puts the header above it. */
      gtk_list_view_scroll_to (self->list, position, GTK_LIST_SCROLL_FOCUS, NULL);
      priel_pinned_header_scroll_to_section (self->header, position);
    }
  }
}

static void
dispose (GObject *object)
{
  PrielSectionSheet *self = PRIEL_SECTION_SHEET (object);

  if (self->header)
    g_signal_handlers_disconnect_by_data (self->header, self);
  g_clear_object (&self->header);
  watch (self);
  g_clear_handle_id (&self->rebuild_id, g_source_remove);
  g_clear_pointer (&self->expression, gtk_expression_unref);
  g_clear_object (&self->chosen);
  if (self->box) {
    adw_dialog_set_child (ADW_DIALOG (self), NULL);
    self->box = NULL;
  }

  G_OBJECT_CLASS (priel_section_sheet_parent_class)->dispose (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielSectionSheet *self = PRIEL_SECTION_SHEET (object);

  switch (prop_id) {
  case PROP_PINNED_HEADER:
    g_value_set_object (value, self->header);
    break;
  case PROP_EXPRESSION:
    gtk_value_set_expression (value, self->expression);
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
  PrielSectionSheet *self = PRIEL_SECTION_SHEET (object);

  switch (prop_id) {
  case PROP_PINNED_HEADER:
    priel_section_sheet_set_pinned_header (self, g_value_get_object (value));
    break;
  case PROP_EXPRESSION:
    priel_section_sheet_set_expression (self, gtk_value_get_expression (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_section_sheet_class_init (PrielSectionSheetClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  item_quark = g_quark_from_static_string ("priel-section-item");
  position_quark = g_quark_from_static_string ("priel-section-position");

  object_class->dispose = dispose;
  object_class->get_property = get_property;
  object_class->set_property = set_property;
  GTK_WIDGET_CLASS (klass)->root = root;
  ADW_DIALOG_CLASS (klass)->closed = closed;

  /**
   * PrielSectionSheet:pinned-header:
   *
   * The header whose list the sheet goes to a section of.
   */
  props[PROP_PINNED_HEADER] = g_param_spec_object ("pinned-header", NULL, NULL, PRIEL_TYPE_PINNED_HEADER,
                                                   G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielSectionSheet:expression: (type GtkExpression)
   *
   * Makes the text of a key, a string, from the first item of a section.
   *
   * A section whose text is empty has no key.
   */
  props[PROP_EXPRESSION] = gtk_param_spec_expression ("expression", NULL, NULL,
                                                      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);
}

static void
priel_section_sheet_init (PrielSectionSheet *self)
{
  GtkWidget *scrolled = gtk_scrolled_window_new ();
  GtkWidget *toolbar = adw_toolbar_view_new ();

  self->box = g_object_new (ADW_TYPE_WRAP_BOX, "child-spacing", KEY_SPACING, "line-spacing", KEY_SPACING,
                            "margin-start", MARGIN_SIDE, "margin-end", MARGIN_SIDE,
                            "margin-top", MARGIN_TOP, "margin-bottom", MARGIN_BOTTOM, NULL);

  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scrolled), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), self->box);
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), scrolled);

  /* Translators: the title above the letters of a long list. Choose one, and the list goes there. */
  adw_dialog_set_title (ADW_DIALOG (self), _ ("Jump To"));
  priel_dialog_fill (ADW_DIALOG (self), toolbar, CONTENT_WIDTH, ADW_LENGTH_UNIT_PX);
}

/* ---- public API ---- */

/**
 * priel_section_sheet_new:
 * @pinned_header: (nullable): the header of the list
 * @expression: (nullable) (transfer full): makes the text of a key from the first item of a section
 *
 * Creates a sheet with the sections of a list.
 *
 * Returns: (transfer floating): the new sheet, to be presented
 */
AdwDialog *
priel_section_sheet_new (PrielPinnedHeader *pinned_header,
                         GtkExpression     *expression)
{
  AdwDialog *sheet;

  g_return_val_if_fail (pinned_header == NULL || PRIEL_IS_PINNED_HEADER (pinned_header), NULL);
  g_return_val_if_fail (expression == NULL || GTK_IS_EXPRESSION (expression), NULL);

  sheet = g_object_new (PRIEL_TYPE_SECTION_SHEET, "expression", expression, "pinned-header", pinned_header, NULL);
  g_clear_pointer (&expression, gtk_expression_unref);

  return sheet;
}

/**
 * priel_section_sheet_get_pinned_header:
 * @self: a section sheet
 *
 * Gets the header whose list the sheet goes to a section of.
 *
 * Returns: (transfer none) (nullable): the header
 */
PrielPinnedHeader *
priel_section_sheet_get_pinned_header (PrielSectionSheet *self)
{
  g_return_val_if_fail (PRIEL_IS_SECTION_SHEET (self), NULL);

  return self->header;
}

/**
 * priel_section_sheet_set_pinned_header:
 * @self: a section sheet
 * @pinned_header: (nullable): the header of the list
 *
 * Sets the header whose list the sheet goes to a section of.
 */
void
priel_section_sheet_set_pinned_header (PrielSectionSheet *self,
                                       PrielPinnedHeader *pinned_header)
{
  g_return_if_fail (PRIEL_IS_SECTION_SHEET (self));
  g_return_if_fail (pinned_header == NULL || PRIEL_IS_PINNED_HEADER (pinned_header));

  if (self->header == pinned_header)
    return;

  if (self->header)
    g_signal_handlers_disconnect_by_data (self->header, self);
  g_set_object (&self->header, pinned_header);
  if (pinned_header)
    g_signal_connect_swapped (pinned_header, "notify::child", G_CALLBACK (queue_rebuild), self);
  rebuild (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_PINNED_HEADER]);
}

/**
 * priel_section_sheet_get_expression:
 * @self: a section sheet
 *
 * Gets what makes the text of a key.
 *
 * Returns: (transfer none) (nullable): the expression
 */
GtkExpression *
priel_section_sheet_get_expression (PrielSectionSheet *self)
{
  g_return_val_if_fail (PRIEL_IS_SECTION_SHEET (self), NULL);

  return self->expression;
}

/**
 * priel_section_sheet_set_expression:
 * @self: a section sheet
 * @expression: (nullable): makes the text of a key from the first item of a section
 *
 * Sets what makes the text of a key.
 */
void
priel_section_sheet_set_expression (PrielSectionSheet *self,
                                    GtkExpression     *expression)
{
  g_return_if_fail (PRIEL_IS_SECTION_SHEET (self));
  g_return_if_fail (expression == NULL || GTK_IS_EXPRESSION (expression));

  if (self->expression == expression)
    return;

  g_clear_pointer (&self->expression, gtk_expression_unref);
  if (expression)
    self->expression = gtk_expression_ref (expression);
  rebuild (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_EXPRESSION]);
}

/* ---- the test seam ---- */

GtkWidget *
priel_section_sheet_get_key_box (PrielSectionSheet *self)
{
  return self->box;
}
