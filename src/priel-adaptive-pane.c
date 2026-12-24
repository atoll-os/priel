/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-adaptive-pane-private.h"

#include "priel-announce-private.h"
#include "priel-dialog-size-private.h"

#define _(s) g_dgettext ("priel", s)

#define PANE_WIDTH_SP 360

/**
 * PrielAdaptivePane:
 *
 * One detail view beside a main view, shown in the place the window has room for: inline, in a
 * dialog, in a popover, or in a bottom sheet.
 *
 * The pane holds a main child, which is always shown, and a pane: a header with a title and a
 * close button over one content child from the host. The pane is closed or open. Open, it
 * stands in one of the presentations that the host selects with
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
 * # A popover that becomes a sheet
 *
 * `popover` is for content that belongs to a button or to a place in the main child, such as a list
 * to choose from or the details of an event. Make the button the child, and set two presentations:
 *
 * ```
 * no breakpoint         presentation = sheet
 * min-width: 600sp      presentation = popover
 * ```
 *
 * The popover has no header and is as large as its content. It points at the whole child, or at the
 * rectangle set with [method@Priel.AdaptivePane.set_pointing_to]. It shows only while the pane is
 * mapped, and it needs a visible child to point at: while the button is hidden, use `dialog`. What a
 * person typed, the scroll position and the focus stay when the window changes its width.
 *
 * # Closing
 *
 * The close button, Escape, a press outside of the pane and swiping the sheet down close the pane
 * and emit [signal@Priel.AdaptivePane::closed]. Setting [property@Priel.AdaptivePane:open] to
 * `FALSE` closes it without the signal.
 *
 * # CSS nodes
 *
 * ```
 * adaptive-pane
 * ├── <the main child>
 * ├── popover                               once it was shown as one
 * ╰── toolbarview.sidebar-pane.end          while open inline; otherwise the dialog's or popover's child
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
 * at medium priority, because no focus moves. The popover is a `DIALOG` with the pane's title as its
 * name. Give the button that opens it `GTK_ACCESSIBLE_PROPERTY_HAS_POPUP`.
 */

typedef enum {
  PLACE_NONE,
  PLACE_INLINE,
  PLACE_MODAL,
  PLACE_POPOVER,
} Place;

struct _PrielAdaptivePane
{
  GtkWidget parent_instance;

  GtkWidget *main_child;
  GtkWidget *toolbar;
  GtkWidget *header;
  GtkWidget *window_title;
  GtkWidget *close_button;
  GtkWidget *content;

  char                         *title;
  PrielAdaptivePanePresentation presentation;
  gboolean                      open;
  GtkWidget                    *initial_focus;

  Place               place;
  AdwDialog          *dialog;
  gulong              dialog_closed_id;
  AdwDialog          *leaving; /* closed, and still on its way out with the toolbar view in it */
  gulong              leaving_unmap_id;
  guint               leaving_idle_id;
  GtkWidget          *pending_focus;
  gboolean            has_selection; /* of the entry that has the focus while the toolbar view moves */
  int                 selection_bound;
  int                 cursor;
  guint               focus_guard_id;
  guint               focus_frames;
  guint               focus_held;
  GtkEventController *escape;
  GtkWidget          *remembered;

  GtkWidget   *popover;
  gulong       popover_closed_id;
  GdkRectangle pointing_to;
  gboolean     has_pointing_to;
  gboolean     can_pop_up; /* mapped for long enough that a popover finds its surface */
  guint        can_pop_up_id;
  GtkWidget   *unmapped_focus; /* what had the focus when the toolbar view was unmapped, with the place and the frame */
  Place        unmapped_place;
  gint64       unmapped_frame;
  GtkWidget   *hidden_focus; /* where the focus was when the popover went with the pane */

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
  PROP_INITIAL_FOCUS,
  N_PROPS
};

enum {
  SIGNAL_CLOSED,
  N_SIGNALS
};

static GParamSpec *props[N_PROPS];
static guint       signals[N_SIGNALS];

G_DEFINE_ENUM_TYPE (PrielAdaptivePanePresentation, priel_adaptive_pane_presentation, G_DEFINE_ENUM_VALUE (PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET, "sheet"), G_DEFINE_ENUM_VALUE (PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG, "dialog"), G_DEFINE_ENUM_VALUE (PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE, "inline"), G_DEFINE_ENUM_VALUE (PRIEL_ADAPTIVE_PANE_PRESENTATION_POPOVER, "popover"))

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

static void
return_focus (PrielAdaptivePane *self)
{
  GtkWidget *target = self->remembered;

  if (target && gtk_widget_get_mapped (target) && gtk_widget_get_focusable (target) &&
      gtk_widget_is_sensitive (target) && !inside_toolbar (self, target))
    gtk_widget_grab_focus (target);
  else if (self->main_child)
    gtk_widget_grab_focus (self->main_child);
}

/* Closing inline matters only when the focus is inside the pane. */
static void
restore_focus_inline (PrielAdaptivePane *self)
{
  if (inside_toolbar (self, window_focus (self)))
    return_focus (self);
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

static GtkEventController *
escape_controller (PrielAdaptivePane *self)
{
  GtkEventController *controller = gtk_shortcut_controller_new ();
  GtkShortcut        *shortcut = gtk_shortcut_new (gtk_keyval_trigger_new (GDK_KEY_Escape, 0),
                                                   gtk_callback_action_new (escape_cb, self, NULL));

  gtk_shortcut_controller_add_shortcut (GTK_SHORTCUT_CONTROLLER (controller), shortcut);
  return controller;
}

static void
place_inline (PrielAdaptivePane *self)
{
  gtk_widget_set_visible (self->header, TRUE);
  gtk_widget_insert_before (self->toolbar, GTK_WIDGET (self), NULL);
  gtk_widget_add_css_class (self->toolbar, "sidebar-pane");
  gtk_widget_add_css_class (self->toolbar, "end");
  gtk_accessible_update_relation (GTK_ACCESSIBLE (self->toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY,
                                  self->window_title, NULL, -1);

  self->escape = escape_controller (self);
  gtk_widget_add_controller (self->toolbar, self->escape);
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
  priel_dialog_empty (dialog);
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
  priel_dialog_empty (dialog);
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

  gtk_widget_set_visible (self->header, TRUE);
  self->dialog = g_object_ref_sink (adw_dialog_new ());
  adw_dialog_set_title (self->dialog, self->title);
  adw_dialog_set_presentation_mode (self->dialog, dialog_mode (self));
  priel_dialog_fill (self->dialog, self->toolbar, PANE_WIDTH_SP, ADW_LENGTH_UNIT_SP);
  self->dialog_closed_id = g_signal_connect (self->dialog, "closed", G_CALLBACK (dialog_closed_cb), self);
  self->place = PLACE_MODAL;
  gtk_accessible_reset_relation (GTK_ACCESSIBLE (self->toolbar), GTK_ACCESSIBLE_RELATION_LABELLED_BY);
  adw_dialog_present (self->dialog, GTK_WIDGET (self));
}

/* ---- the popover ---- */

/* A press outside. Escape and the app come by priel_adaptive_pane_set_open (). */
static void
popover_closed_cb (PrielAdaptivePane *self)
{
  if (self->place == PLACE_POPOVER)
    close_by_person (self);
}

static void
create_popover (PrielAdaptivePane *self)
{
  self->popover = g_object_new (GTK_TYPE_POPOVER, "accessible-role", GTK_ACCESSIBLE_ROLE_DIALOG, NULL);
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->popover), GTK_ACCESSIBLE_PROPERTY_LABEL, self->title, -1);
  gtk_popover_set_pointing_to (GTK_POPOVER (self->popover), self->has_pointing_to ? &self->pointing_to : NULL);
  /* GTK's own Escape gives the focus to the pane and not to what had it. This one is asked first. */
  gtk_widget_add_controller (self->popover, escape_controller (self));
  self->popover_closed_id = g_signal_connect_swapped (self->popover, "closed", G_CALLBACK (popover_closed_cb), self);
  gtk_widget_set_parent (self->popover, GTK_WIDGET (self));
}

/* The toolbar view stays in the popover until it is needed elsewhere: the popover may be in the
 * middle of closing. */
static void
empty_popover (PrielAdaptivePane *self)
{
  if (self->popover && gtk_popover_get_child (GTK_POPOVER (self->popover)))
    gtk_popover_set_child (GTK_POPOVER (self->popover), NULL);
}

static gboolean
can_take_focus (GtkWidget *widget)
{
  if (!gtk_widget_get_visible (widget) || !gtk_widget_get_sensitive (widget) || !gtk_widget_get_can_focus (widget))
    return FALSE;
  if (gtk_widget_get_focusable (widget))
    return TRUE;
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child)) {
    if (can_take_focus (child))
      return TRUE;
  }
  return FALSE;
}

static void
place_popover (PrielAdaptivePane *self)
{
  GtkWidget *content = priel_adaptive_pane_get_content (self);

  if (!self->popover)
    create_popover (self);

  gtk_widget_set_visible (self->header, FALSE);
  gtk_popover_set_child (GTK_POPOVER (self->popover), self->toolbar);
  self->place = PLACE_POPOVER;
  /* Something in a dialog must have the focus, or a screen reader does not follow. GTK relies on it
   * too: gtk_popover_focus () fails when nothing in the window has it. */
  gtk_widget_set_focusable (self->popover, !content || !can_take_focus (content));
  if (gtk_widget_get_focusable (self->popover))
    gtk_root_set_focus (gtk_widget_get_root (GTK_WIDGET (self)), self->popover);
}

/* Not gtk_popover_popdown (), which moves the focus. */
static void
unplace_popover (PrielAdaptivePane *self)
{
  self->place = PLACE_NONE;
  gtk_widget_set_visible (self->popover, FALSE);
}

/* ---- putting the pane where it belongs ---- */

static Place
desired_place (PrielAdaptivePane *self)
{
  if (!self->open)
    return PLACE_NONE;
  if (self->presentation == PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE)
    return PLACE_INLINE;
  if (self->presentation == PRIEL_ADAPTIVE_PANE_PRESENTATION_POPOVER)
    return self->can_pop_up ? PLACE_POPOVER : PLACE_NONE;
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

/* An entry selects all its text whenever the focus is moved to it, and the next key would replace it. */
static void
note_selection (PrielAdaptivePane *self,
                GtkWidget         *focus)
{
  int start, end;

  self->has_selection = GTK_IS_EDITABLE (focus);
  if (!self->has_selection)
    return;
  gtk_editable_get_selection_bounds (GTK_EDITABLE (focus), &start, &end);
  self->cursor = gtk_editable_get_position (GTK_EDITABLE (focus));
  self->selection_bound = self->cursor == start ? end : start;
}

static void
give_selection (PrielAdaptivePane *self,
                GtkWidget         *focus)
{
  int start, end;

  if (!self->has_selection || !GTK_IS_EDITABLE (focus))
    return;
  gtk_editable_get_selection_bounds (GTK_EDITABLE (focus), &start, &end);
  if (start != MIN (self->cursor, self->selection_bound) || end != MAX (self->cursor, self->selection_bound))
    gtk_editable_select_region (GTK_EDITABLE (focus), self->selection_bound, self->cursor);
}

static void
give_focus (PrielAdaptivePane *self,
            GtkWidget         *focus)
{
  if (self->dialog)
    adw_dialog_set_focus (self->dialog, focus);
  /* Setting the window's focus also cancels the move GtkWindow has queued for after the paint. */
  if (gtk_widget_is_visible (focus))
    gtk_root_set_focus (gtk_widget_get_root (GTK_WIDGET (self)), focus);
  give_selection (self, focus);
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
  give_selection (self, target);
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

/* A breakpoint of the window hides everything for a frame, the dialog too, and hidden widgets lose the
 * focus. The window gives it back to what is in its content; a dialog gives it to its first control. So
 * the pane notes what had it and gives it back, as it does when it moves the toolbar view itself. */
#define HIDDEN_BY_BREAKPOINT_FRAMES 3

static gint64
frame_counter (PrielAdaptivePane *self)
{
  GdkFrameClock *clock = gtk_widget_get_frame_clock (GTK_WIDGET (self));

  return clock ? gdk_frame_clock_get_frame_counter (clock) : 0;
}

static void
toolbar_unmap_cb (PrielAdaptivePane *self)
{
  GtkWidget *focus = window_focus (self);

  /* GTK moves the focus after the paint. */
  g_set_weak_pointer (&self->unmapped_focus, inside_toolbar (self, focus) ? focus : NULL);
  if (!self->unmapped_focus)
    return;
  self->unmapped_place = self->place;
  self->unmapped_frame = frame_counter (self);
  if (!self->focus_guard_id)
    note_selection (self, self->unmapped_focus);
}

static void
toolbar_map_cb (PrielAdaptivePane *self)
{
  if (self->unmapped_focus && self->open && self->place != PLACE_NONE && self->place == self->unmapped_place &&
      !self->focus_guard_id && frame_counter (self) - self->unmapped_frame <= HIDDEN_BY_BREAKPOINT_FRAMES)
    keep_focus (self, self->unmapped_focus);
  g_clear_weak_pointer (&self->unmapped_focus);
}

/* Gives the focus to what the app wants to have it first, and says what has it then: an entry hands
 * it on to its text. NULL when that widget cannot have it now, and the container chooses. */
static GtkWidget *
take_initial_focus (PrielAdaptivePane *self)
{
  GtkWidget *widget = self->initial_focus;

  if (!inside_toolbar (self, widget))
    return NULL;
  for (GtkWidget *w = widget; w != self->toolbar; w = gtk_widget_get_parent (w)) {
    if (!gtk_widget_get_visible (w))
      return NULL;
  }
  if (!gtk_widget_grab_focus (widget) || !inside_toolbar (self, window_focus (self)))
    return NULL;
  self->has_selection = FALSE;
  return window_focus (self);
}

static void
reconcile (PrielAdaptivePane *self)
{
  Place      to = desired_place (self);
  Place      from = self->place;
  GtkWidget *inside = NULL;

  if (!self->open)
    g_clear_weak_pointer (&self->hidden_focus);

  if (from == to) {
    if (to == PLACE_MODAL && self->dialog && adw_dialog_get_presentation_mode (self->dialog) != dialog_mode (self)) {
      GtkWidget *kept = window_focus (self);

      if (!inside_toolbar (self, kept))
        kept = NULL;
      note_selection (self, kept);
      adw_dialog_set_presentation_mode (self->dialog, dialog_mode (self));
      if (kept)
        keep_focus (self, kept);
    }
    return;
  }

  /* Before the toolbar view moves, note the focus if it is inside, and give it back after. */
  if (inside_toolbar (self, window_focus (self))) {
    g_set_weak_pointer (&inside, window_focus (self));
    note_selection (self, inside);
  }
  stop_focus_guard (self);

  if (from == PLACE_INLINE) {
    if (!self->open)
      restore_focus_inline (self);
    unplace_inline (self);
  } else if (from == PLACE_MODAL) {
    /* The host's own change: no `closed`. */
    self->place = PLACE_NONE;
    if (!self->open && self->dialog)
      adw_dialog_force_close (self->dialog);
    else
      teardown_dialog (self);
  } else if (from == PLACE_POPOVER) {
    unplace_popover (self);
    /* Where a press outside put the focus, it stays. */
    if (!self->open && (inside || !window_focus (self)))
      return_focus (self);
  }

  /* The pane can cross to another place while it is open, so every opening counts. A popover that comes
   * back with the pane is not one. */
  if (from == PLACE_NONE && !self->hidden_focus)
    remember_focus (self);
  if (to != PLACE_NONE) {
    take_back (self);
    empty_popover (self);
    if (!inside && self->hidden_focus)
      g_set_weak_pointer (&inside, self->hidden_focus);
    g_clear_weak_pointer (&self->hidden_focus);
  } else if (self->open) {
    g_set_weak_pointer (&self->hidden_focus, inside);
  }

  if (to == PLACE_INLINE) {
    place_inline (self);
    if (from == PLACE_NONE && self->title && *self->title)
      priel_announce (GTK_ACCESSIBLE (self), self->title, GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
    if (inside)
      keep_focus (self, inside);
  } else if (to == PLACE_MODAL) {
    place_modal (self);
    if (!inside)
      g_set_weak_pointer (&inside, take_initial_focus (self));
    if (inside && self->dialog)
      keep_focus (self, inside);
  } else if (to == PLACE_POPOVER) {
    place_popover (self);
    /* Before it shows, or GTK gives the focus to the first control. */
    if (!inside)
      g_set_weak_pointer (&inside, take_initial_focus (self));
    /* The app may have closed the pane in between. */
    if (self->place == PLACE_POPOVER)
      gtk_popover_popup (GTK_POPOVER (self->popover));
    /* The header went, and its close button with it. */
    if (inside && gtk_widget_is_visible (inside))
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
    gtk_widget_queue_resize (adw_dialog_get_child (self->dialog));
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
  g_clear_weak_pointer (&self->unmapped_focus);
  if (self->settings) {
    g_clear_signal_handler (&self->settings_id, self->settings);
    g_clear_object (&self->settings);
  }

  GTK_WIDGET_CLASS (priel_adaptive_pane_parent_class)->unroot (widget);
}

/* From within a map the window has no surface yet that a popover could belong to. */
static gboolean
can_pop_up_tick (GtkWidget           *widget,
                 GdkFrameClock *clock G_GNUC_UNUSED,
                 gpointer data        G_GNUC_UNUSED)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);

  self->can_pop_up_id = 0;
  self->can_pop_up = TRUE;
  reconcile (self);
  return G_SOURCE_REMOVE;
}

static void
map (GtkWidget *widget)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);

  GTK_WIDGET_CLASS (priel_adaptive_pane_parent_class)->map (widget);

  if (!self->can_pop_up_id)
    self->can_pop_up_id = gtk_widget_add_tick_callback (widget, can_pop_up_tick, NULL, NULL);
}

/* A breakpoint hides what it changes for a frame. The popover goes with the pane and comes back with
 * it, and the pane stays open. */
static void
unmap (GtkWidget *widget)
{
  PrielAdaptivePane *self = PRIEL_ADAPTIVE_PANE (widget);

  if (self->can_pop_up_id)
    gtk_widget_remove_tick_callback (widget, self->can_pop_up_id);
  self->can_pop_up_id = 0;
  self->can_pop_up = FALSE;
  if (self->place == PLACE_POPOVER)
    reconcile (self);

  GTK_WIDGET_CLASS (priel_adaptive_pane_parent_class)->unmap (widget);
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

  if (self->place == PLACE_POPOVER)
    gtk_popover_present (GTK_POPOVER (self->popover));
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
  if (self->popover) {
    self->place = PLACE_NONE;
    g_clear_signal_handler (&self->popover_closed_id, self->popover);
    empty_popover (self);
    g_clear_pointer (&self->popover, gtk_widget_unparent);
  }
  g_clear_weak_pointer (&self->hidden_focus);
  g_clear_weak_pointer (&self->initial_focus);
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
  case PROP_INITIAL_FOCUS:
    g_value_set_object (value, self->initial_focus);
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
  case PROP_INITIAL_FOCUS:
    priel_adaptive_pane_set_initial_focus (self, g_value_get_object (value));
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
  widget_class->map = map;
  widget_class->unmap = unmap;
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

  /**
   * PrielAdaptivePane:initial-focus:
   *
   * The widget in the content that gets the focus when the pane opens.
   *
   * Without it the first control gets the focus. When that is an entry, a phone also opens its
   * on-screen keyboard; name another widget here, such as the list below a search, to keep it closed.
   *
   * The breakpoint that sets the presentation can set this too: the list in a sheet, the search in a
   * popover.
   *
   * It has no effect where opening moves no focus, which is inline, and while the widget is hidden or
   * insensitive. The pane holds no reference to it.
   */
  props[PROP_INITIAL_FOCUS] = g_param_spec_object ("initial-focus", NULL, NULL, GTK_TYPE_WIDGET,
                                                   G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);

  /**
   * PrielAdaptivePane::closed:
   * @self: the pane
   *
   * Emitted when the person closed the pane: the close button, Escape, a press outside of it or
   * a swipe down. Emitted after [property@Priel.AdaptivePane:open] is `FALSE`. Never
   * emitted by a change from code.
   */
  signals[SIGNAL_CLOSED] = g_signal_new ("closed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL,
                                         G_TYPE_NONE, 0);

  gtk_widget_class_set_css_name (widget_class, "adaptive-pane");
}

static void
priel_adaptive_pane_init (PrielAdaptivePane *self)
{
  self->title = g_strdup ("");
  self->presentation = PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET;

  self->toolbar = g_object_ref_sink (adw_toolbar_view_new ());
  g_signal_connect_object (self->toolbar, "unmap", G_CALLBACK (toolbar_unmap_cb), self, G_CONNECT_SWAPPED);
  g_signal_connect_object (self->toolbar, "map", G_CALLBACK (toolbar_map_cb), self, G_CONNECT_SWAPPED | G_CONNECT_AFTER);
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->toolbar), GTK_ACCESSIBLE_PROPERTY_LABEL, NULL, -1);

  self->header = adw_header_bar_new ();
  adw_header_bar_set_show_start_title_buttons (ADW_HEADER_BAR (self->header), FALSE);
  adw_header_bar_set_show_end_title_buttons (ADW_HEADER_BAR (self->header), FALSE);
  self->window_title = adw_window_title_new ("", NULL);
  adw_header_bar_set_title_widget (ADW_HEADER_BAR (self->header), self->window_title);

  self->close_button = gtk_button_new_from_icon_name ("window-close-symbolic");
  gtk_widget_add_css_class (self->close_button, "flat");
  gtk_widget_set_tooltip_text (self->close_button, _ ("Close"));
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->close_button), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Close"), -1);
  g_signal_connect (self->close_button, "clicked", G_CALLBACK (close_clicked_cb), self);
  adw_header_bar_pack_end (ADW_HEADER_BAR (self->header), self->close_button);

  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (self->toolbar), self->header);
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
  if (self->popover)
    gtk_accessible_update_property (GTK_ACCESSIBLE (self->popover), GTK_ACCESSIBLE_PROPERTY_LABEL, title, -1);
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

/**
 * priel_adaptive_pane_get_initial_focus:
 * @self: a pane
 *
 * Returns: (transfer none) (nullable): the widget that gets the focus when the pane opens
 */
GtkWidget *
priel_adaptive_pane_get_initial_focus (PrielAdaptivePane *self)
{
  g_return_val_if_fail (PRIEL_IS_ADAPTIVE_PANE (self), NULL);

  return self->initial_focus;
}

/**
 * priel_adaptive_pane_set_initial_focus:
 * @self: a pane
 * @widget: (nullable): a widget in the content, or `NULL` for the first control
 *
 * Sets the widget that gets the focus when the pane opens. An open pane keeps the focus where it is.
 */
void
priel_adaptive_pane_set_initial_focus (PrielAdaptivePane *self,
                                       GtkWidget         *widget)
{
  g_return_if_fail (PRIEL_IS_ADAPTIVE_PANE (self));
  g_return_if_fail (widget == NULL || GTK_IS_WIDGET (widget));

  if (g_set_weak_pointer (&self->initial_focus, widget))
    g_object_notify_by_pspec (G_OBJECT (self), props[PROP_INITIAL_FOCUS]);
}

/**
 * priel_adaptive_pane_get_pointing_to:
 * @self: a pane
 * @rect: (out caller-allocates): the rectangle
 *
 * Gets what the popover points at.
 *
 * Returns: whether a rectangle is set. Without one the popover points at the whole child
 */
gboolean
priel_adaptive_pane_get_pointing_to (PrielAdaptivePane *self,
                                     GdkRectangle      *rect)
{
  g_return_val_if_fail (PRIEL_IS_ADAPTIVE_PANE (self), FALSE);
  g_return_val_if_fail (rect != NULL, FALSE);

  *rect = self->pointing_to;
  return self->has_pointing_to;
}

/**
 * priel_adaptive_pane_set_pointing_to:
 * @self: a pane
 * @rect: (nullable): a rectangle in the pane's coordinates, or `NULL` for the whole child
 *
 * Sets what the popover points at, such as the event in a calendar whose details it shows.
 *
 * It has no effect on the other presentations.
 */
void
priel_adaptive_pane_set_pointing_to (PrielAdaptivePane  *self,
                                     const GdkRectangle *rect)
{
  g_return_if_fail (PRIEL_IS_ADAPTIVE_PANE (self));

  self->has_pointing_to = rect != NULL;
  self->pointing_to = rect ? *rect : (GdkRectangle){ 0 };
  if (self->popover)
    gtk_popover_set_pointing_to (GTK_POPOVER (self->popover), rect);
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

GtkWidget *
priel_adaptive_pane_get_popover (PrielAdaptivePane *self)
{
  return self->popover;
}
