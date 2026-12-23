/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* What the composer's widgets do with the rules of composer-rules.c: keys, defaults, the action
 * button and the slots. Builds widgets, so it needs a display. */

#include <adwaita.h>
#include <priel.h>

#include "priel-composer-bar-private.h"
#include "priel-message-entry-private.h"
#include "priel-test-log.h"

typedef struct
{
  guint count;
  char *text;
} Submitted;

static void
on_submit (PrielMessageEntry *entry G_GNUC_UNUSED,
           const char              *text,
           Submitted               *s)
{
  s->count++;
  g_free (s->text);
  s->text = g_strdup (text);
}

static void
test_entry_keys (void)
{
  GtkWidget         *entry = g_object_ref_sink (priel_message_entry_new ());
  PrielMessageEntry *e = PRIEL_MESSAGE_ENTRY (entry);
  Submitted          s = { 0 };
  g_autofree char   *text = NULL;

  g_signal_connect (e, "submit", G_CALLBACK (on_submit), &s);

  /* blank: consumed, nothing submitted */
  priel_message_entry_set_text (e, " \n ");
  g_assert_true (priel_message_entry_handle_key (e, GDK_KEY_Return, 0, NULL));
  g_assert_cmpuint (s.count, ==, 0);

  /* text: submitted untrimmed, not cleared */
  priel_message_entry_set_text (e, " hi\n");
  g_assert_true (priel_message_entry_handle_key (e, GDK_KEY_KP_Enter, 0, NULL));
  g_assert_cmpuint (s.count, ==, 1);
  g_assert_cmpstr (s.text, ==, " hi\n");
  text = priel_message_entry_get_text (e);
  g_assert_cmpstr (text, ==, " hi\n");

  /* Shift and Ctrl break the line */
  priel_message_entry_set_text (e, "a");
  g_free (text);
  g_assert_true (priel_message_entry_handle_key (e, GDK_KEY_Return, GDK_SHIFT_MASK, NULL));
  g_assert_true (priel_message_entry_handle_key (e, GDK_KEY_Return, GDK_CONTROL_MASK, NULL));
  text = priel_message_entry_get_text (e);
  g_assert_cmpuint (s.count, ==, 1);
  g_assert_cmpint (strlen (text), ==, 3);

  /* Alt, a letter: passed on */
  g_assert_false (priel_message_entry_handle_key (e, GDK_KEY_Return, GDK_ALT_MASK, NULL));
  g_assert_false (priel_message_entry_handle_key (e, GDK_KEY_a, 0, NULL));

  /* read-only and insensitive: passed on */
  priel_message_entry_set_editable (e, FALSE);
  g_assert_false (gtk_text_view_get_editable (GTK_TEXT_VIEW (priel_message_entry_get_text_view (e))));
  g_assert_false (priel_message_entry_handle_key (e, GDK_KEY_Return, 0, NULL));
  priel_message_entry_set_editable (e, TRUE);
  gtk_widget_set_sensitive (entry, FALSE);
  g_assert_false (priel_message_entry_handle_key (e, GDK_KEY_Return, 0, NULL));
  g_assert_cmpuint (s.count, ==, 1);

  g_free (s.text);
  g_object_unref (entry);
}

static void
test_lines_and_defaults (void)
{
  GtkWidget         *entry = g_object_ref_sink (priel_message_entry_new ());
  PrielMessageEntry *e = PRIEL_MESSAGE_ENTRY (entry);

  g_assert_cmpuint (priel_message_entry_get_min_lines (e), ==, 1);
  g_assert_cmpuint (priel_message_entry_get_max_lines (e), ==, 5);
  g_assert_false (priel_message_entry_get_accepts_tab (e));
  g_assert_true (priel_message_entry_get_editable (e));
  g_assert_cmpstr (priel_message_entry_get_hint (e), ==, "Message");
  g_object_unref (entry);
}

static void
on_changed (PrielMessageEntry *e G_GNUC_UNUSED,
            guint               *count)
{
  (*count)++;
}

static void
test_buffer (void)
{
  GtkWidget         *entry = g_object_ref_sink (priel_message_entry_new ());
  PrielMessageEntry *e = PRIEL_MESSAGE_ENTRY (entry);
  GtkTextBuffer     *buffer = priel_message_entry_get_buffer (e);
  GtkTextBuffer     *prop = NULL;
  guint              changed = 0;
  char              *text;

  g_assert_true (buffer == gtk_text_view_get_buffer (GTK_TEXT_VIEW (priel_message_entry_get_text_view (e))));
  g_object_get (entry, "buffer", &prop, NULL);
  g_assert_true (prop == buffer);
  g_object_unref (prop);

  g_signal_connect (e, "changed", G_CALLBACK (on_changed), &changed);
  priel_message_entry_set_text (e, "On way");
  changed = 0;
  {
    GtkTextIter at;

    gtk_text_buffer_get_iter_at_offset (buffer, &at, 3);
    gtk_text_buffer_place_cursor (buffer, &at);
  }
  gtk_text_buffer_insert_at_cursor (buffer, "my ", -1);
  text = priel_message_entry_get_text (e);
  g_assert_cmpstr (text, ==, "On my way");
  g_assert_cmpuint (changed, ==, 1);
  g_free (text);
  g_object_unref (entry);
}

static void
test_bar_action (void)
{
  GtkWidget         *widget = g_object_ref_sink (priel_composer_bar_new ());
  PrielComposerBar  *bar = PRIEL_COMPOSER_BAR (widget);
  PrielMessageEntry *e = priel_composer_bar_get_entry (bar);
  GtkWidget         *button = priel_composer_bar_get_button (bar);
  Submitted          s = { 0 };

  g_signal_connect (e, "submit", G_CALLBACK (on_submit), &s);

  g_assert_false (gtk_widget_get_sensitive (button));
  priel_message_entry_set_text (e, "  ");
  g_assert_false (gtk_widget_get_sensitive (button));
  priel_message_entry_set_text (e, "On my way");
  g_assert_true (gtk_widget_get_sensitive (button));
  g_assert_true (gtk_widget_has_css_class (button, "suggested-action"));

  g_signal_emit_by_name (button, "clicked");
  g_assert_cmpuint (s.count, ==, 1);
  g_assert_cmpstr (s.text, ==, "On my way");

  priel_composer_bar_set_action (bar, "process-stop-symbolic", "Stop", PRIEL_COMPOSER_ACTION_ROLE_DESTRUCTIVE, TRUE);
  g_assert_true (gtk_widget_has_css_class (button, "destructive-action"));
  g_assert_false (gtk_widget_has_css_class (button, "suggested-action"));
  g_assert_cmpstr (gtk_widget_get_tooltip_text (button), ==, "Stop");
  priel_message_entry_set_text (e, "");
  g_assert_true (gtk_widget_get_sensitive (button));
  priel_composer_bar_reset_action (bar);
  g_assert_false (gtk_widget_get_sensitive (button));
  g_assert_cmpstr (gtk_widget_get_tooltip_text (button), ==, "Send");

  g_free (s.text);
  g_object_unref (widget);
}

typedef struct
{
  guint pressed;
  guint released;
  guint cancelled;
  guint activated;
  int   held_ms;
} Held;

static void
on_pressed (PrielComposerBar *bar G_GNUC_UNUSED,
            Held                 *h)
{
  h->pressed++;
}

static void
on_released (PrielComposerBar *bar G_GNUC_UNUSED,
             int                   held_ms,
             Held                 *h)
{
  h->released++;
  h->held_ms = held_ms;
}

static void
on_cancelled (PrielComposerBar *bar G_GNUC_UNUSED,
              Held                 *h)
{
  h->cancelled++;
}

static void
on_activated (PrielComposerBar *bar G_GNUC_UNUSED,
              Held                 *h)
{
  h->activated++;
}

/* The "action button" section's press-and-hold table, row by row. */
/* GtkButton's own click gesture: the one that is not the bar's, which carries a name. */
static GtkPropagationPhase
own_click_phase (GtkWidget *button)
{
  g_autoptr (GListModel) controllers = gtk_widget_observe_controllers (button);

  for (guint i = 0; i < g_list_model_get_n_items (controllers); i++) {
    g_autoptr (GtkEventController) controller = g_list_model_get_item (controllers, i);

    if (GTK_IS_GESTURE_CLICK (controller) &&
        g_strcmp0 (gtk_event_controller_get_name (controller), "priel-composer-hold") != 0)
      return gtk_event_controller_get_propagation_phase (controller);
  }
  g_assert_not_reached ();
}

static void
test_bar_hold (void)
{
  GtkWidget        *widget = g_object_ref_sink (priel_composer_bar_new ());
  PrielComposerBar *bar = PRIEL_COMPOSER_BAR (widget);
  GtkWidget        *button = priel_composer_bar_get_button (bar);
  Held              h = { 0 };
  gboolean          hold = TRUE;

  g_signal_connect (bar, "action-pressed", G_CALLBACK (on_pressed), &h);
  g_signal_connect (bar, "action-released", G_CALLBACK (on_released), &h);
  g_signal_connect (bar, "action-cancelled", G_CALLBACK (on_cancelled), &h);
  g_signal_connect (bar, "action-activated", G_CALLBACK (on_activated), &h);

  /* off by default, and the default Send never holds */
  g_assert_false (priel_composer_bar_get_action_hold (bar));
  g_assert_false (priel_composer_bar_holds (bar));
  priel_composer_bar_set_action_hold (bar, TRUE);
  g_object_get (bar, "action-hold", &hold, NULL);
  g_assert_true (hold);
  g_assert_false (priel_composer_bar_holds (bar));

  priel_composer_bar_set_action (bar, "audio-input-microphone-symbolic", "Hold to talk", PRIEL_COMPOSER_ACTION_ROLE_PLAIN, TRUE);
  g_assert_true (priel_composer_bar_holds (bar));
  g_assert_false (gtk_widget_has_css_class (button, "suggested-action"));
  /* the button's own click gesture is off while the action holds: it would take the press */
  g_assert_cmpuint (own_click_phase (button), ==, GTK_PHASE_NONE);
  priel_composer_bar_set_action_hold (bar, FALSE);
  g_assert_cmpuint (own_click_phase (button), ==, GTK_PHASE_CAPTURE);
  priel_composer_bar_set_action_hold (bar, TRUE);
  priel_composer_bar_reset_action (bar);
  g_assert_cmpuint (own_click_phase (button), ==, GTK_PHASE_CAPTURE);
  priel_composer_bar_set_action (bar, "audio-input-microphone-symbolic", "Hold to talk", PRIEL_COMPOSER_ACTION_ROLE_PLAIN, TRUE);
  g_assert_cmpuint (own_click_phase (button), ==, GTK_PHASE_NONE);

  /* the press is reported at once and shows as pressed; the release carries the time held */
  priel_composer_bar_hold_press (bar);
  g_assert_cmpuint (h.pressed, ==, 1);
  g_assert_cmpuint (h.released, ==, 0);
  g_assert_true (gtk_widget_get_state_flags (button) & GTK_STATE_FLAG_ACTIVE);
  g_usleep (30 * 1000);
  priel_composer_bar_hold_release (bar);
  g_assert_cmpuint (h.released, ==, 1);
  g_assert_cmpint (h.held_ms, >=, 30);
  g_assert_cmpint (h.held_ms, <, 5000);
  g_assert_false (gtk_widget_get_state_flags (button) & GTK_STATE_FLAG_ACTIVE);

  /* a release or a cancellation without a press is nothing */
  priel_composer_bar_hold_release (bar);
  priel_composer_bar_hold_cancel (bar);
  g_assert_cmpuint (h.released, ==, 1);
  g_assert_cmpuint (h.cancelled, ==, 0);

  /* a cancelled press is not a release */
  priel_composer_bar_hold_press (bar);
  priel_composer_bar_hold_cancel (bar);
  g_assert_cmpuint (h.pressed, ==, 2);
  g_assert_cmpuint (h.released, ==, 1);
  g_assert_cmpuint (h.cancelled, ==, 1);
  g_assert_false (gtk_widget_get_state_flags (button) & GTK_STATE_FLAG_ACTIVE);

  /* a press under way ends with its release though the action stopped holding meanwhile */
  priel_composer_bar_hold_press (bar);
  priel_composer_bar_set_action (bar, "go-up-symbolic", "Send", PRIEL_COMPOSER_ACTION_ROLE_SUGGESTED, TRUE);
  priel_composer_bar_set_action_hold (bar, FALSE);
  g_assert_false (priel_composer_bar_holds (bar));
  priel_composer_bar_hold_release (bar);
  g_assert_cmpuint (h.released, ==, 2);

  /* the keyboard's activation stays the tap signal, holding or not */
  g_assert_cmpuint (h.activated, ==, 0);
  priel_composer_bar_set_action_hold (bar, TRUE);
  g_signal_emit_by_name (button, "clicked");
  g_assert_cmpuint (h.activated, ==, 1);
  g_assert_cmpuint (h.pressed, ==, 3);

  g_object_unref (widget);
}

/* One button, its icon swapped: the same name leaves the stack alone, another one is shown. */
static void
test_bar_icon (void)
{
  GtkWidget        *widget = g_object_ref_sink (priel_composer_bar_new ());
  PrielComposerBar *bar = PRIEL_COMPOSER_BAR (widget);
  GtkWidget        *button = priel_composer_bar_get_button (bar);
  GtkWidget        *stack = gtk_button_get_child (GTK_BUTTON (button));
  GtkWidget        *shown;

  g_assert_true (GTK_IS_STACK (stack));
  g_assert_true (gtk_widget_has_css_class (button, "image-button"));
  g_assert_cmpint (gtk_stack_get_transition_type (GTK_STACK (stack)), ==, GTK_STACK_TRANSITION_TYPE_CROSSFADE);
  g_assert_cmpstr (priel_composer_bar_get_icon_name (bar), ==, "go-up-symbolic");
  shown = gtk_stack_get_visible_child (GTK_STACK (stack));

  priel_composer_bar_set_action (bar, "go-up-symbolic", "Send now", PRIEL_COMPOSER_ACTION_ROLE_SUGGESTED, TRUE);
  g_assert_true (gtk_stack_get_visible_child (GTK_STACK (stack)) == shown);

  priel_composer_bar_set_action (bar, "process-stop-symbolic", "Stop", PRIEL_COMPOSER_ACTION_ROLE_DESTRUCTIVE, TRUE);
  g_assert_true (gtk_stack_get_visible_child (GTK_STACK (stack)) != shown);
  g_assert_cmpstr (priel_composer_bar_get_icon_name (bar), ==, "process-stop-symbolic");
  g_assert_cmpstr (gtk_image_get_icon_name (GTK_IMAGE (gtk_stack_get_visible_child (GTK_STACK (stack)))), ==,
                   "process-stop-symbolic");

  priel_composer_bar_reset_action (bar);
  g_assert_true (gtk_stack_get_visible_child (GTK_STACK (stack)) == shown);
  g_assert_cmpstr (priel_composer_bar_get_icon_name (bar), ==, "go-up-symbolic");

  g_object_unref (widget);
}

static void
test_bar_slots (void)
{
  GtkWidget        *widget = g_object_ref_sink (priel_composer_bar_new ());
  PrielComposerBar *bar = PRIEL_COMPOSER_BAR (widget);
  GtkWidget        *attach = g_object_ref_sink (gtk_button_new ());
  GtkWidget        *emoji = g_object_ref_sink (gtk_button_new ());
  GtkWidget        *start, *end;

  priel_composer_bar_pack_start (bar, attach);
  priel_composer_bar_pack_end (bar, emoji);
  start = gtk_widget_get_parent (attach);
  end = gtk_widget_get_parent (emoji);
  g_assert_true (start != end);
  g_assert_true (gtk_widget_get_visible (start));
  g_assert_true (gtk_widget_get_visible (end));

  priel_composer_bar_remove (bar, emoji);
  g_assert_null (gtk_widget_get_parent (emoji));
  g_assert_false (gtk_widget_get_visible (end));
  priel_composer_bar_remove (bar, attach);
  g_assert_null (gtk_widget_get_parent (attach));
  g_assert_false (gtk_widget_get_visible (start));

  g_object_unref (attach);
  g_object_unref (emoji);
  g_object_unref (widget);
}

/* A draft restored into a buffer that has outlived its entry. */
static void
test_buffer_outlives_entry (void)
{
  GtkWidget     *entry = g_object_ref_sink (priel_message_entry_new ());
  GtkTextBuffer *buffer = g_object_ref (priel_message_entry_get_buffer (PRIEL_MESSAGE_ENTRY (entry)));

  g_object_unref (entry);
  gtk_text_buffer_set_text (buffer, "late", -1);
  g_object_unref (buffer);
}

/* Any order and any size of the two line counts; GTK would log a critical. */
static void
test_line_limits (void)
{
  GtkWidget         *entry = g_object_ref_sink (priel_message_entry_new ());
  PrielMessageEntry *e = PRIEL_MESSAGE_ENTRY (entry);
  GtkWidget         *scrolled = gtk_widget_get_ancestor (priel_message_entry_get_text_view (e), GTK_TYPE_SCROLLED_WINDOW);
  int                floor_height, cap, five;

  five = gtk_scrolled_window_get_max_content_height (GTK_SCROLLED_WINDOW (scrolled));
  priel_message_entry_set_min_lines (e, 8);
  floor_height = gtk_scrolled_window_get_min_content_height (GTK_SCROLLED_WINDOW (scrolled));
  g_assert_cmpint (floor_height, >, five);
  priel_message_entry_set_min_lines (e, 1);
  priel_message_entry_set_max_lines (e, G_MAXUINT);
  cap = gtk_scrolled_window_get_max_content_height (GTK_SCROLLED_WINDOW (scrolled));
  g_assert_cmpint (cap, >, floor_height);
  priel_message_entry_set_min_lines (e, G_MAXUINT);
  g_assert_cmpint (gtk_scrolled_window_get_min_content_height (GTK_SCROLLED_WINDOW (scrolled)), >, 0);
  g_object_unref (entry);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/composer-widgets/entry-keys", test_entry_keys);
  g_test_add_func ("/composer-widgets/defaults", test_lines_and_defaults);
  g_test_add_func ("/composer-widgets/buffer", test_buffer);
  g_test_add_func ("/composer-widgets/bar-action", test_bar_action);
  g_test_add_func ("/composer-widgets/bar-hold", test_bar_hold);
  g_test_add_func ("/composer-widgets/bar-icon", test_bar_icon);
  g_test_add_func ("/composer-widgets/bar-slots", test_bar_slots);
  g_test_add_func ("/composer-widgets/buffer-outlives-entry", test_buffer_outlives_entry);
  g_test_add_func ("/composer-widgets/line-limits", test_line_limits);
  return g_test_run ();
}
