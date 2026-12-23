/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-adaptive-pane-private.h"

#include "priel-announce-private.h"

#define _(s) g_dgettext ("priel", s)

#define PANE_WIDTH_SP 360

/**
 * PrielAdaptivePane:
 *
 * One detail view beside a main view, shown in the place the window has room for: inline, in a
 * dialog, or in a bottom sheet.
 *
 * The pane holds a main child, which is always shown, and a pane: a header with a title and a
 * close button over one content child from the host. The pane is closed or open. Open, it
 * stands in one of three presentations that the host selects with
 * [property@Priel.AdaptivePane:presentation], normally from the breakpoints of its window:
 *
 * ```
 * no breakpoint         presentation = sheet
 * min-width: 600sp      presentation = dialog
 * min-width: 1024sp     presentation = inline       added last
 * ```
 *
 * `inline` is a 360 sp column at the end of the main child; `dialog` and `sheet` are one
 * `AdwDialog` whose presentation mode follows. A modal pane needs the pane to sit in an
 * `AdwWindow` or an `AdwApplicationWindow`. Changing the presentation while the pane is open
 * moves the same widgets and keeps the focus.
 *
 * The close button, Escape, a press on the dimmed area and swiping the sheet down close the pane
 * and emit [signal@Priel.AdaptivePane::closed]. Setting [property@Priel.AdaptivePane:open] to
 * `FALSE` closes it without the signal.
 *
 * # CSS nodes
 *
 * ```
 * adaptive-pane
 * ├── <the main child>
 * ╰── toolbarview.sidebar-pane.end          while open inline; otherwise the dialog's child
 *     ├── headerbar
 *     │   ├── windowtitle
 *     │   ╰── button.flat                   close
 *     ╰── <the content>
 * ```
 *
 * # Accessibility
 *
 * As dialog or sheet the container is the `AdwDialog`, titled with the pane's title. The toolbar
 * view is a `GROUP`; inline it is labelled by the title, and opening inline announces the title
 * at medium priority, because no focus moves.
 */

typedef enum {
  PLACE_NONE,
  PLACE_INLINE,
  PLACE_MODAL,
} Place;

struct _PrielAdaptivePane
{
  GtkWidget parent_instance;

  GtkWidget *main_child;
  GtkWidget *toolbar;
  GtkWidget *window_title;
  GtkWidget *close_button;
  GtkWidget *content;

  char                         *title;
  PrielAdaptivePanePresentation presentation;
  gboolean                      open;

  Place               place;
  AdwDialog          *dialog;
  gulong              dialog_closed_id;
  AdwDialog          *leaving; /* closed, and still on its way out with the toolbar view in it */
  gulong              leaving_unmap_id;
  guint               leaving_idle_id;
  GtkWidget          *pending_focus;
  guint               focus_guard_id;
  guint               focus_frames;
  guint               focus_held;
  GtkEventController *escape;
  GtkWidget          *remembered;

  GtkSettings *settings;
  gulong       settings_id;
};

enum {
  PROP_0,
  PROP_CHILD,
  PROP_PRESENTATION,
  PROP_CONTENT,
  PROP_TITLE,
  PROP_OPEN,
  N_PROPS
};

enum {
  SIGNAL_CLOSED,
  N_SIGNALS
};

static GParamSpec *props[N_PROPS];
static guint       signals[N_SIGNALS];

G_DEFINE_ENUM_TYPE (PrielAdaptivePanePresentation, priel_adaptive_pane_presentation, G_DEFINE_ENUM_VALUE (PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET, "sheet"), G_DEFINE_ENUM_VALUE (PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG, "dialog"), G_DEFINE_ENUM_VALUE (PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE, "inline"))

G_DEFINE_FINAL_TYPE (PrielAdaptivePane, priel_adaptive_pane, GTK_TYPE_WIDGET)

static void reconcile (PrielAdaptivePane *self);

/* ---- sizes and focus ---- */

static int
sp_to_px (PrielAdaptivePane *self,
          double             sp)
{
  return (int) round (adw_length_unit_to_px (ADW_LENGTH_UNIT_SP, sp, gtk_widget_get_settings (GTK_WIDGET (self))));
}

/* The inline width: 360 sp, or the toolbar's own minimum when that is larger. */
static int
inline_width (PrielAdaptivePane *self)
{
  int min = 0;

  gtk_widget_measure (self->toolbar, GTK_ORIENTATION_HORIZONTAL, -1, &min, NULL, NULL, NULL);
  return MAX (sp_to_px (self, PANE_WIDTH_SP), min);
}

static GtkWidget *
window_focus (PrielAdaptivePane *self)
{
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (self));

  return root ? gtk_root_get_focus (root) : NULL;
}

static gboolean
inside_toolbar (PrielAdaptivePane *self,
                GtkWidget         *widget)
{
  return widget && (widget == self->toolbar || gtk_widget_is_ancestor (widget, self->toolbar));
}

static void
remember_focus (PrielAdaptivePane *self)
{
  /* Opened again on its way out, the pane has the focus itself. */
  if (!inside_toolbar (self, window_focus (self)))
    g_set_weak_pointer (&self->remembered, window_focus (self));
}

/* Closing inline matters only when the focus is inside the pane. */
static void
restore_focus_inline (PrielAdaptivePane *self)
{
  GtkWidget *target = self->remembered;

  if (!inside_toolbar (self, window_focus (self)))
    return;

  if (target && gtk_widget_get_mapped (target) && gtk_widget_get_focusable (target) &&
      gtk_widget_is_sensitive (target) && !inside_toolbar (self, target))
    gtk_widget_grab_focus (target);
  else if (self->main_child)
    gtk_widget_grab_focus (self->main_child);
}

/* The close button and Escape. The app may let go of the pane in a handler. */
static void
close_by_person (PrielAdaptivePane *self)
{
  g_object_ref (self);
  priel_adaptive_pane_set_open (self, FALSE);
  g_signal_emit (self, signals[SIGNAL_CLOSED], 0);
  g_object_unref (self);
}

/* ---- the inline place ---- */

static gboolean
escape_cb (GtkWidget *widget G_GNUC_UNUSED,
           GVariant *args    G_GNUC_UNUSED,
           gpointer          user_data)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (user_data);

  if (!self->open)
    return GDK_EVENT_PROPAGATE;

  close_by_person (self);
  return GDK_EVENT_STOP;
}

static void
place_inline (PrielAdaptivePane *self)
{
  GtkEventController *controller;
  GtkShortcut        *shortcut;

  gtk_widget_insert_before (self->toolbar, GTK_WIDGET (self), NULL);
  gtk_widget_add_css_class (self->toolbar, "sidebar-pane");
  gtk_widget_add_css_class (self->toolbar, "end");
  gtk_accessible_update_relation (GTK_ACCESSIBLE (self->toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY,
                                  self->window_title, NULL, -1);

  controller = gtk_shortcut_controller_new ();
  shortcut = gtk_shortcut_new (gtk_keyval_trigger_new (GDK_KEY_Escape, 0),
                               gtk_callback_action_new (escape_cb, self, NULL));
  gtk_shortcut_controller_add_shortcut (GTK_SHORTCUT_CONTROLLER (controller), shortcut);
  gtk_widget_add_controller (self->toolbar, controller);
  self->escape = controller;
  self->place = PLACE_INLINE;
}

static void
unplace_inline (PrielAdaptivePane *self)
{
  if (self->escape) {
    gtk_widget_remove_controller (self->toolbar, self->escape);
    self->escape = NULL;
  }
  gtk_widget_remove_css_class (self->toolbar, "sidebar-pane");
  gtk_widget_remove_css_class (self->toolbar, "end");
  gtk_accessible_reset_relation (GTK_ACCESSIBLE (self->toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY);
  if (gtk_widget_get_parent (self->toolbar) == GTK_WIDGET (self))
    gtk_widget_unparent (self->toolbar);
  self->place = PLACE_NONE;
}

/* ---- the modal place ---- */

static AdwDialogPresentationMode
dialog_mode (PrielAdaptivePane *self)
{
  return self->presentation == PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG ? ADW_DIALOG_AUTO : ADW_DIALOG_BOTTOM_SHEET;
}

/* The dialog that is leaving gives the toolbar view back: at the end of its animation, or before when
 * the pane needs it. Hidden first, so no empty card stays. */
static void
take_back (PrielAdaptivePane *self)
{
  AdwDialog *dialog = g_steal_pointer (&self->leaving);

  if (!dialog)
    return;
  g_clear_signal_handler (&self->leaving_unmap_id, dialog);
  g_clear_handle_id (&self->leaving_idle_id, g_source_remove);
  gtk_widget_set_visible (GTK_WIDGET (dialog), FALSE);
  adw_dialog_set_child (dialog, NULL);
  g_object_unref (dialog);
}

static gboolean
take_back_idle (gpointer data)
{
  PrielAdaptivePane *self = data;

  self->leaving_idle_id = 0;
  take_back (self);
  return G_SOURCE_REMOVE;
}

/* Not from within the unmap: the window is taking the dialog out of its layers. */
static void
leaving_unmap_cb (PrielAdaptivePane *self)
{
  if (!self->leaving_idle_id)
    self->leaving_idle_id = g_idle_add (take_back_idle, self);
}

/* The dialog gives the toolbar view back at once: hidden first, so no empty card stays on the
 * dimmed window while it closes. */
static gboolean
force_close_idle (gpointer data)
{
  AdwDialog *dialog = data;

  adw_dialog_force_close (dialog);
  return G_SOURCE_REMOVE;
}

/* With `later`, the force-close waits for an idle: from `unroot` it would pull the dialog out of
 * the window's layers while the window is still unparenting them. */
static void
teardown_dialog_full (PrielAdaptivePane *self,
                      gboolean           later)
{
  AdwDialog *dialog = self->dialog;

  take_back (self);
  if (!dialog)
    return;

  self->dialog = NULL;
  g_signal_handler_disconnect (dialog, self->dialog_closed_id);
  self->dialog_closed_id = 0;
  gtk_widget_set_visible (GTK_WIDGET (dialog), FALSE);
  adw_dialog_set_child (dialog, NULL);
  if (later)
    g_idle_add_full (G_PRIORITY_DEFAULT_IDLE, force_close_idle, dialog, g_object_unref);
  else {
    adw_dialog_force_close (dialog);
    g_object_unref (dialog);
  }
}

static void
teardown_dialog (PrielAdaptivePane *self)
{
  teardown_dialog_full (self, FALSE);
}

/* AdwDialog says that it closed when it begins to: its content goes along until it is gone. */
static void
dialog_closed_cb (AdwDialog         *dialog,
                  PrielAdaptivePane *self)
{
  gboolean by_person = self->place == PLACE_MODAL;

  if (dialog != self->dialog)
    return;

  g_clear_signal_handler (&self->dialog_closed_id, dialog);
  self->leaving = g_steal_pointer (&self->dialog);
  self->leaving_unmap_id = g_signal_connect_swapped (dialog, "unmap", G_CALLBACK (leaving_unmap_cb), self);
  if (!gtk_widget_get_mapped (GTK_WIDGET (dialog)))
    leaving_unmap_cb (self);

  if (by_person) {
    g_object_ref (self);
    self->place = PLACE_NONE;
    self->open = FALSE;
    g_object_notify_by_pspec (G_OBJECT (self), props[PROP_OPEN]);
    g_signal_emit (self, signals[SIGNAL_CLOSED], 0);
    g_object_unref (self);
  }
}

static void
place_modal (PrielAdaptivePane *self)
{
  teardown_dialog (self);

  self->dialog = g_object_ref_sink (adw_dialog_new ());
  adw_dialog_set_title (self->dialog, self->title);
  adw_dialog_set_content_width (self->dialog, sp_to_px (self, PANE_WIDTH_SP));
  /* content-height stays at its default, -1, the content's natural height: setting -1 explicitly
   * makes AdwDialog read 200 (measured, libadwaita 1.9). */
  adw_dialog_set_presentation_mode (self->dialog, dialog_mode (self));
  adw_dialog_set_child (self->dialog, self->toolbar);
  self->dialog_closed_id = g_signal_connect (self->dialog, "closed", G_CALLBACK (dialog_closed_cb), self);
  self->place = PLACE_MODAL;
  gtk_accessible_reset_relation (GTK_ACCESSIBLE (self->toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY);
  adw_dialog_present (self->dialog, GTK_WIDGET (self));
}

/* ---- putting the pane where it belongs ---- */

static Place
desired_place (PrielAdaptivePane *self)
{
  if (!self->open)
    return PLACE_NONE;
  if (self->presentation == PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE)
    return PLACE_INLINE;
  return gtk_widget_get_root (GTK_WIDGET (self)) ? PLACE_MODAL : PLACE_NONE;
}

/* The widget that had the focus before the toolbar view moved keeps it, and three things take it
 * away in the frames after the move, in an order only the frame clock decides: a breakpoint bin
 * that hides its child for a frame (the window's on a resize, the dialog's own when it turns into
 * a bottom sheet) makes GtkWindow move the focus after the paint, the bin then focuses its own
 * first child on its next tick, and AdwDialog moves it to its first stop on its second map tick.
 * So the focus is given back on every frame until it has held for FOCUS_HELD_FRAMES in a row. The
 * tick callback keeps the frame clock running, so the guard ends within a few frames and does not
 * stay armed to override a later move of the person's. */
#define FOCUS_HELD_FRAMES 3
#define FOCUS_GUARD_MAX_FRAMES 30

static void
give_focus (PrielAdaptivePane *self,
            GtkWidget         *focus)
{
  if (self->dialog)
    adw_dialog_set_focus (self->dialog, focus);
  /* Setting the window's focus also cancels the move GtkWindow has queued for after the paint. */
  if (gtk_widget_is_visible (focus))
    gtk_root_set_focus (gtk_widget_get_root (GTK_WIDGET (self)), focus);
}

static void
stop_focus_guard (PrielAdaptivePane *self)
{
  if (self->focus_guard_id)
    gtk_widget_remove_tick_callback (GTK_WIDGET (self), self->focus_guard_id);
  self->focus_guard_id = 0;
  g_clear_weak_pointer (&self->pending_focus);
}

static gboolean
focus_guard_tick (GtkWidget           *widget,
                  GdkFrameClock *clock G_GNUC_UNUSED,
                  gpointer data        G_GNUC_UNUSED)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);
  GtkWidget         *target = self->pending_focus;
  gboolean           held;

  if (!target || !inside_toolbar (self, target) || !gtk_widget_get_root (target) ||
      ++self->focus_frames > FOCUS_GUARD_MAX_FRAMES) {
    self->focus_guard_id = 0;
    g_clear_weak_pointer (&self->pending_focus);
    return G_SOURCE_REMOVE;
  }

  held = window_focus (self) == target && (!self->dialog || adw_dialog_get_focus (self->dialog) == target);
  if (!held) {
    self->focus_held = 0;
    give_focus (self, target);
    return G_SOURCE_CONTINUE;
  }
  if (++self->focus_held < FOCUS_HELD_FRAMES)
    return G_SOURCE_CONTINUE;

  self->focus_guard_id = 0;
  g_clear_weak_pointer (&self->pending_focus);
  return G_SOURCE_REMOVE;
}

static void
keep_focus (PrielAdaptivePane *self,
            GtkWidget         *focus)
{
  give_focus (self, focus);
  g_set_weak_pointer (&self->pending_focus, focus);
  self->focus_frames = 0;
  self->focus_held = 0;
  if (!self->focus_guard_id)
    self->focus_guard_id = gtk_widget_add_tick_callback (GTK_WIDGET (self), focus_guard_tick, NULL, NULL);
}

static void
reconcile (PrielAdaptivePane *self)
{
  Place      to = desired_place (self);
  Place      from = self->place;
  GtkWidget *inside = NULL;

  if (from == to) {
    if (to == PLACE_MODAL && self->dialog && adw_dialog_get_presentation_mode (self->dialog) != dialog_mode (self)) {
      GtkWidget *kept = window_focus (self);

      if (!inside_toolbar (self, kept))
        kept = NULL;
      adw_dialog_set_presentation_mode (self->dialog, dialog_mode (self));
      if (kept)
        keep_focus (self, kept);
    }
    return;
  }

  /* Before the toolbar view moves, note the focus if it is inside, and give it back after. */
  if (inside_toolbar (self, window_focus (self)))
    g_set_weak_pointer (&inside, window_focus (self));
  stop_focus_guard (self);

  if (from == PLACE_INLINE) {
    if (to == PLACE_NONE)
      restore_focus_inline (self);
    unplace_inline (self);
  } else if (from == PLACE_MODAL) {
    /* The host's own change: no `closed`. */
    self->place = PLACE_NONE;
    if (to == PLACE_NONE && self->dialog)
      adw_dialog_force_close (self->dialog);
    else
      teardown_dialog (self);
  }

  /* The pane can cross to another place while it is open, so every opening counts. */
  if (from == PLACE_NONE)
    remember_focus (self);
  if (to != PLACE_NONE)
    take_back (self);

  if (to == PLACE_INLINE) {
    place_inline (self);
    if (from == PLACE_NONE && self->title && *self->title)
      priel_announce (GTK_ACCESSIBLE (self), self->title, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
    if (inside)
      keep_focus (self, inside);
  } else if (to == PLACE_MODAL) {
    place_modal (self);
    if (inside && self->dialog)
      keep_focus (self, inside);
  }

  g_clear_weak_pointer (&inside);
}

static void
close_clicked_cb (GtkButton *button  G_GNUC_UNUSED,
                  PrielAdaptivePane *self)
{
  close_by_person (self);
}

static void
settings_changed_cb (GtkSettings *settings G_GNUC_UNUSED,
                     GParamSpec *pspec     G_GNUC_UNUSED,
                     PrielAdaptivePane    *self)
{
  if (self->dialog)
    adw_dialog_set_content_width (self->dialog, sp_to_px (self, PANE_WIDTH_SP));
  gtk_widget_queue_resize (GTK_WIDGET (self));
}

/* ---- GtkWidget ---- */

static void
root (GtkWidget *widget)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);

  GTK_WIDGET_CLASS (priel_adaptive_pane_parent_class)->root (widget);

  self->settings = g_object_ref (gtk_widget_get_settings (widget));
  self->settings_id = g_signal_connect (self->settings, "notify::gtk-xft-dpi", G_CALLBACK (settings_changed_cb), self);
  reconcile (self);
}

static void
unroot (GtkWidget *widget)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);

  stop_focus_guard (self);
  if (self->place == PLACE_MODAL) {
    self->place = PLACE_NONE;
    teardown_dialog_full (self, TRUE);
  }
  take_back (self);
  if (self->settings) {
    g_clear_signal_handler (&self->settings_id, self->settings);
    g_clear_object (&self->settings);
  }

  GTK_WIDGET_CLASS (priel_adaptive_pane_parent_class)->unroot (widget);
}

static gboolean
grab_focus (GtkWidget *widget)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);

  if (self->main_child && gtk_widget_grab_focus (self->main_child))
    return TRUE;
  return self->place == PLACE_INLINE && gtk_widget_grab_focus (self->toolbar);
}

static void
measure (GtkWidget     *widget,
         GtkOrientation orientation,
         int            for_size,
         int           *minimum,
         int           *natural,
         int           *minimum_baseline,
         int           *natural_baseline)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);
  gboolean           inl = self->place == PLACE_INLINE;
  int                pane_w = inl ? inline_width (self) : 0;
  int                min = 0, nat = 0;

  if (self->main_child && gtk_widget_should_layout (self->main_child)) {
    if (orientation == GTK_ORIENTATION_HORIZONTAL)
      gtk_widget_measure (self->main_child, orientation, -1, &min, &nat, NULL, NULL);
    else
      gtk_widget_measure (self->main_child, orientation, for_size < 0 ? -1 : MAX (for_size - pane_w, 0), &min, &nat, NULL, NULL);
  }

  if (inl) {
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
      min += pane_w;
      nat += pane_w;
    } else {
      int pmin = 0, pnat = 0;

      gtk_widget_measure (self->toolbar, orientation, pane_w, &pmin, &pnat, NULL, NULL);
      min = MAX (min, pmin);
      nat = MAX (nat, pnat);
    }
  }

  if (minimum)
    *minimum = min;
  if (natural)
    *natural = nat;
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
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);
  gboolean           rtl = gtk_widget_get_direction (widget) == GTK_TEXT_DIR_RTL;
  int                pane_w = self->place == PLACE_INLINE ? MIN (inline_width (self), width) : 0;
  int                main_w = width - pane_w;

  if (self->main_child && gtk_widget_should_layout (self->main_child))
    gtk_widget_allocate (self->main_child, main_w, height, -1,
                         gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (rtl ? pane_w : 0, 0)));

  if (self->place == PLACE_INLINE)
    gtk_widget_allocate (self->toolbar, pane_w, height, -1,
                         gsk_transform_translate (NULL, &GRAPHENE_POINT_INIT (rtl ? 0 : main_w, 0)));
}

static void
dispose (GObject *object)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (object);

  if (self->place == PLACE_MODAL) {
    self->place = PLACE_NONE;
    teardown_dialog (self);
  }
  take_back (self);
  if (self->place == PLACE_INLINE)
    unplace_inline (self);
  g_clear_pointer (&self->main_child, gtk_widget_unparent);
  g_clear_object (&self->toolbar);
  g_clear_weak_pointer (&self->remembered);
  stop_focus_guard (self);

  G_OBJECT_CLASS (priel_adaptive_pane_parent_class)->dispose (object);
}

static void
finalize (GObject *object)
{
  g_free (PRIEL_ADAPTIVE_PANE (object)->title);

  G_OBJECT_CLASS (priel_adaptive_pane_parent_class)->finalize (object);
}

static void
get_property (GObject    *object,
              guint       prop_id,
              GValue     *value,
              GParamSpec *pspec)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (object);

  switch (prop_id) {
  case PROP_CHILD:
    g_value_set_object (value, self->main_child);
    break;
  case PROP_PRESENTATION:
    g_value_set_enum (value, self->presentation);
    break;
  case PROP_CONTENT:
    g_value_set_object (value, priel_adaptive_pane_get_content (self));
    break;
  case PROP_TITLE:
    g_value_set_string (value, self->title);
    break;
  case PROP_OPEN:
    g_value_set_boolean (value, self->open);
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
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (object);

  switch (prop_id) {
  case PROP_CHILD:
    priel_adaptive_pane_set_child (self, g_value_get_object (value));
    break;
  case PROP_PRESENTATION:
    priel_adaptive_pane_set_presentation (self, g_value_get_enum (value));
    break;
  case PROP_CONTENT:
    priel_adaptive_pane_set_content (self, g_value_get_object (value));
    break;
  case PROP_TITLE:
    priel_adaptive_pane_set_title (self, g_value_get_string (value));
    break;
  case PROP_OPEN:
    priel_adaptive_pane_set_open (self, g_value_get_boolean (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_adaptive_pane_class_init (PrielAdaptivePaneClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = dispose;
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  widget_class->root = root;
  widget_class->unroot = unroot;
  widget_class->grab_focus = grab_focus;
  widget_class->measure = measure;
  widget_class->size_allocate = size_allocate;

  /**
   * PrielAdaptivePane:child:
   *
   * The main view, always shown.
   */
  props[PROP_CHILD] = g_param_spec_object ("child", NULL, NULL, GTK_TYPE_WIDGET,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielAdaptivePane:presentation:
   *
   * Where the pane is shown while it is open. The host sets it from its window's breakpoints.
   * Changing it with the pane open moves the pane without closing it.
   */
  props[PROP_PRESENTATION] = g_param_spec_enum ("presentation", NULL, NULL, PRIEL_TYPE_ADAPTIVE_PANE_PRESENTATION,
                                                PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET,
                                                G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielAdaptivePane:content:
   *
   * The pane's content, under its header. It stays after the pane closes.
   */
  props[PROP_CONTENT] = g_param_spec_object ("content", NULL, NULL, GTK_TYPE_WIDGET,
                                             G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielAdaptivePane:title:
   *
   * The pane's title, plain. It is the header's title and the dialog's.
   */
  props[PROP_TITLE] = g_param_spec_string ("title", NULL, NULL, "",
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  /**
   * PrielAdaptivePane:open:
   *
   * Whether the pane is shown. A person's close sets it to `FALSE` and emits
   * [signal@Priel.AdaptivePane::closed]; setting it from code never emits.
   */
  props[PROP_OPEN] = g_param_spec_boolean ("open", NULL, NULL, FALSE,
                                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  /**
   * PrielAdaptivePane::closed:
   * @self: the pane
   *
   * Emitted when the person closed the pane: the close button, Escape, a press on the dimmed
   * area or a swipe down. Emitted after [property@Priel.AdaptivePane:open] is `FALSE`. Never
   * emitted by a change from code.
   */
  signals[SIGNAL_CLOSED] = g_signal_new ("closed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                         G_TYPE_NONE, 0);

  gtk_widget_class_set_css_name (widget_class, "adaptive-pane");
}

static void
priel_adaptive_pane_init (PrielAdaptivePane *self)
{
  GtkWidget *header;

  self->title = g_strdup ("");
  self->presentation = PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET;

  self->toolbar = g_object_ref_sink (adw_toolbar_view_new ());
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->toolbar), GTK_ACCESSIBLE_PROPERTY_LABEL, NULL, -1);

  header = adw_header_bar_new ();
  adw_header_bar_set_show_start_title_buttons (ADW_HEADER_BAR (header), FALSE);
  adw_header_bar_set_show_end_title_buttons (ADW_HEADER_BAR (header), FALSE);
  self->window_title = adw_window_title_new ("", NULL);
  adw_header_bar_set_title_widget (ADW_HEADER_BAR (header), self->window_title);

  self->close_button = gtk_button_new_from_icon_name ("window-close-symbolic");
  gtk_widget_add_css_class (self->close_button, "flat");
  gtk_widget_set_tooltip_text (self->close_button, _ ("Close"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->close_button), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Close"), -1);
  g_signal_connect (self->close_button, "clicked", G_CALLBACK (close_clicked_cb), self);
  adw_header_bar_pack_end (ADW_HEADER_BAR (header), self->close_button);

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (self->toolbar), header);
}

/* ---- public API ---- */

/**
 * priel_adaptive_pane_new:
 *
 * Creates a new `PrielAdaptivePane`.
 *
 * Returns: (transfer floating): the new pane
 */
GtkWidget *
priel_adaptive_pane_new (void)
{
  return g_object_new (PRIEL_TYPE_ADAPTIVE_PANE, NULL);
}

/**
 * priel_adaptive_pane_get_child:
 * @self: a pane
 *
 * Returns: (transfer none) (nullable): the main view
 */
GtkWidget *
priel_adaptive_pane_get_child (PrielAdaptivePane *self)
{
  g_return_val_if_fail (PRIEL_IS_ADAPTIVE_PANE (self), NULL);

  return self->main_child;
}

/**
 * priel_adaptive_pane_set_child:
 * @self: a pane
 * @child: (nullable): the main view
 *
 * Sets the main view.
 */
void
priel_adaptive_pane_set_child (PrielAdaptivePane *self,
                               GtkWidget         *child)
{
  g_return_if_fail (PRIEL_IS_ADAPTIVE_PANE (self));
  g_return_if_fail (child == NULL || GTK_IS_WIDGET (child));

  if (self->main_child == child)
    return;
  if (child)
    g_return_if_fail (gtk_widget_get_parent (child) == NULL);

  if (self->main_child)
    gtk_widget_unparent (self->main_child);
  self->main_child = child;
  if (child)
    gtk_widget_insert_after (child, GTK_WIDGET (self), NULL);

  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CHILD]);
}

/**
 * priel_adaptive_pane_get_presentation:
 * @self: a pane
 *
 * Returns: where the pane is shown while open
 */
PrielAdaptivePanePresentation
priel_adaptive_pane_get_presentation (PrielAdaptivePane *self)
{
  g_return_val_if_fail (PRIEL_IS_ADAPTIVE_PANE (self), PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET);

  return self->presentation;
}

/**
 * priel_adaptive_pane_set_presentation:
 * @self: a pane
 * @presentation: where the pane is shown while open
 *
 * Sets where the pane is shown while open. An open pane moves and keeps its focus.
 */
void
priel_adaptive_pane_set_presentation (PrielAdaptivePane            *self,
                                      PrielAdaptivePanePresentation presentation)
{
  g_return_if_fail (PRIEL_IS_ADAPTIVE_PANE (self));

  if (self->presentation == presentation)
    return;

  self->presentation = presentation;
  reconcile (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_PRESENTATION]);
}

/**
 * priel_adaptive_pane_get_content:
 * @self: a pane
 *
 * Returns: (transfer none) (nullable): the pane's content
 */
GtkWidget *
priel_adaptive_pane_get_content (PrielAdaptivePane *self)
{
  g_return_val_if_fail (PRIEL_IS_ADAPTIVE_PANE (self), NULL);

  return adw_toolbar_view_get_content (ADW_TOOLBAR_VIEW (self->toolbar));
}

/**
 * priel_adaptive_pane_set_content:
 * @self: a pane
 * @content: (nullable): the pane's content
 *
 * Sets the pane's content. Opening the pane with new content replaces it in place.
 */
void
priel_adaptive_pane_set_content (PrielAdaptivePane *self,
                                 GtkWidget         *content)
{
  g_return_if_fail (PRIEL_IS_ADAPTIVE_PANE (self));
  g_return_if_fail (content == NULL || GTK_IS_WIDGET (content));

  if (adw_toolbar_view_get_content (ADW_TOOLBAR_VIEW (self->toolbar)) == content)
    return;

  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (self->toolbar), content);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_CONTENT]);
}

/**
 * priel_adaptive_pane_get_title:
 * @self: a pane
 *
 * Returns: (transfer none): the pane's title
 */
const char *
priel_adaptive_pane_get_title (PrielAdaptivePane *self)
{
  g_return_val_if_fail (PRIEL_IS_ADAPTIVE_PANE (self), NULL);

  return self->title;
}

/**
 * priel_adaptive_pane_set_title:
 * @self: a pane
 * @title: (nullable): the pane's title, plain
 *
 * Sets the pane's title.
 */
void
priel_adaptive_pane_set_title (PrielAdaptivePane *self,
                               const char        *title)
{
  g_return_if_fail (PRIEL_IS_ADAPTIVE_PANE (self));

  title = title ? title : "";
  if (g_strcmp0 (self->title, title) == 0)
    return;

  g_free (self->title);
  self->title = g_strdup (title);
  adw_window_title_set_title (ADW_WINDOW_TITLE (self->window_title), title);
  if (self->dialog)
    adw_dialog_set_title (self->dialog, title);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_TITLE]);
}

/**
 * priel_adaptive_pane_get_open:
 * @self: a pane
 *
 * Returns: whether the pane is shown
 */
gboolean
priel_adaptive_pane_get_open (PrielAdaptivePane *self)
{
  g_return_val_if_fail (PRIEL_IS_ADAPTIVE_PANE (self), FALSE);

  return self->open;
}

/**
 * priel_adaptive_pane_set_open:
 * @self: a pane
 * @open: whether the pane is shown
 *
 * Opens or closes the pane. Closing from code emits no `closed`.
 */
void
priel_adaptive_pane_set_open (PrielAdaptivePane *self,
                              gboolean           open)
{
  g_return_if_fail (PRIEL_IS_ADAPTIVE_PANE (self));

  open = !!open;
  if (self->open == open)
    return;

  self->open = open;
  reconcile (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_OPEN]);
}

/* ---- the test seam ---- */

GtkWidget *
priel_adaptive_pane_get_toolbar (PrielAdaptivePane *self)
{
  return self->toolbar;
}

GtkWidget *
priel_adaptive_pane_get_close_button (PrielAdaptivePane *self)
{
  return self->close_button;
}

AdwDialog *
priel_adaptive_pane_get_dialog (PrielAdaptivePane *self)
{
  return self->dialog;
}
