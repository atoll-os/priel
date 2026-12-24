/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* What PrielTimePicker tells the input method: where the number is that is typed, so that an on-screen
 * keyboard does not cover it. An input method of the test's own takes notes. */

#include <adwaita.h>
#include <gtk/gtkimmodule.h>
#include <priel.h>

#include "priel-test-log.h"
#include "priel-time-picker-private.h"

typedef struct
{
  GtkIMContext parent_instance;

  GtkWidget   *widget;
  GdkRectangle area;
  GdkRectangle area_at_focus; /* what was known when the input method was switched on */
  GdkRectangle area_at_osk;
  guint        focused;
  guint        osk;
} NotesIM;

typedef GtkIMContextClass NotesIMClass;

static GPtrArray *contexts;

GType notes_im_get_type (void);
G_DEFINE_TYPE (NotesIM, notes_im, GTK_TYPE_IM_CONTEXT)

static void
set_client_widget (GtkIMContext *context, GtkWidget *widget)
{
  ((NotesIM *) context)->widget = widget;
}

static void
set_cursor_location (GtkIMContext *context, GdkRectangle *area)
{
  ((NotesIM *) context)->area = *area;
}

static void
focus_in (GtkIMContext *context)
{
  NotesIM *self = (NotesIM *) context;

  self->focused++;
  self->area_at_focus = self->area;
}

static gboolean
activate_osk (GtkIMContext *context, GdkEvent *event G_GNUC_UNUSED)
{
  NotesIM *self = (NotesIM *) context;

  self->osk++;
  self->area_at_osk = self->area;
  return TRUE;
}

static void
notes_im_finalize (GObject *object)
{
  g_ptr_array_remove (contexts, object);
  G_OBJECT_CLASS (notes_im_parent_class)->finalize (object);
}

static void
notes_im_class_init (NotesIMClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = notes_im_finalize;
  klass->set_client_widget = set_client_widget;
  klass->set_cursor_location = set_cursor_location;
  klass->focus_in = focus_in;
  klass->activate_osk_with_event = activate_osk;
}

static void
notes_im_init (NotesIM *self)
{
  g_ptr_array_add (contexts, self);
}

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static NotesIM *
notes_of (PrielTimeColumn *column)
{
  for (guint i = 0; i < contexts->len; i++) {
    NotesIM *notes = g_ptr_array_index (contexts, i);

    if (notes->widget == GTK_WIDGET (column))
      return notes;
  }
  g_assert_not_reached ();
}

/* The area is the number, to the pixel around it. */
static void
assert_area (PrielTimeColumn *column, const GdkRectangle *area)
{
  graphene_rect_t digits;

  priel_time_column_get_digits (column, &digits);
  g_assert_cmpfloat (digits.size.width, >, 0);
  g_assert_cmpfloat_with_epsilon (area->x, digits.origin.x, 1);
  g_assert_cmpfloat_with_epsilon (area->y, digits.origin.y, 1);
  g_assert_cmpfloat_with_epsilon (area->x + area->width, digits.origin.x + digits.size.width, 1);
  g_assert_cmpfloat_with_epsilon (area->y + area->height, digits.origin.y + digits.size.height, 1);
}

static void
test_area (void)
{
  GtkWidget       *window = gtk_window_new ();
  PrielTimePicker *picker = PRIEL_TIME_PICKER (priel_time_picker_new ());
  PrielTimeColumn *hours = priel_time_picker_get_column (picker, PRIEL_TIME_HOURS);
  PrielTimeColumn *minutes = priel_time_picker_get_column (picker, PRIEL_TIME_MINUTES);
  int              height;

  gtk_window_set_child (GTK_WINDOW (window), GTK_WIDGET (picker));
  gtk_window_set_default_size (GTK_WINDOW (window), 360, 300);
  gtk_window_present (GTK_WINDOW (window));
  spin (300);

  /* A tap opens the keyboard, and the shell knows by then what not to cover. */
  g_assert_true (priel_time_column_edit (hours, NULL));
  g_assert_cmpuint (notes_of (hours)->focused, >=, 1);
  g_assert_cmpuint (notes_of (hours)->osk, ==, 1);
  assert_area (hours, &notes_of (hours)->area_at_focus);
  assert_area (hours, &notes_of (hours)->area_at_osk);

  /* Typing goes on to the minutes, and the area with it. */
  priel_time_column_type (hours, "06");
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (window)) == GTK_WIDGET (minutes));
  g_assert_cmpuint (notes_of (minutes)->focused, >=, 1);
  assert_area (minutes, &notes_of (minutes)->area_at_focus);

  /* Larger text, larger numbers. */
  height = notes_of (minutes)->area.height;
  g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 2 * 96 * 1024, NULL);
  spin (300);
  g_assert_cmpint (notes_of (minutes)->area.height, >, height);
  assert_area (minutes, &notes_of (minutes)->area);
  gtk_window_destroy (GTK_WINDOW (window));
  spin (50);
}

int
main (int   argc,
      char *argv[])
{
  g_setenv ("GTK_IM_MODULE", "priel-notes", TRUE);
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  contexts = g_ptr_array_new ();
  adw_init ();
  g_io_extension_point_implement (GTK_IM_MODULE_EXTENSION_POINT_NAME, notes_im_get_type (), "priel-notes", 0);
  g_test_add_func ("/time-picker-input/area", test_area);
  return g_test_run ();
}
