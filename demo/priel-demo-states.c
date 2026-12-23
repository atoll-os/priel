/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include <adwaita.h>
#include <priel.h>

#include "priel-refresh-view-private.h"
#include "priel-swipe-bin-private.h"

#include "priel-demo-states.h"

typedef struct
{
  GtkWidget *window;
  char      *state;
} Pending;

static void
collect (GtkWidget *widget,
         GType      type,
         GPtrArray *found)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type))
    g_ptr_array_add (found, widget);
  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    collect (child, type, found);
}

static GtkWidget *
find_nth (GtkWidget *window,
          GType      type,
          guint      n)
{
  g_autoptr (GPtrArray) found = g_ptr_array_new ();

  collect (window, type, found);

  return n < found->len ? g_ptr_array_index (found, n) : NULL;
}

/* Row 2 and row 4 of the data set, counted from 1: the second and fourth bin from the top. */
static void
hold_row (GtkWidget     *window,
          guint          row,
          PrielSwipeSide side,
          double         fraction,
          double         px)
{
  GtkWidget *bin = find_nth (window, PRIEL_TYPE_SWIPE_BIN, row - 1);

  if (!bin)
    return;
  priel_swipe_bin_hold (PRIEL_SWIPE_BIN (bin), side, fraction > 0 ? gtk_widget_get_width (bin) * fraction : px,
                        FALSE, 0);
}

static void
hold_pull (GtkWidget *window,
           double     pull)
{
  GtkWidget *view = find_nth (window, PRIEL_TYPE_REFRESH_VIEW, 0);

  if (view)
    priel_refresh_view_hold_pull (PRIEL_REFRESH_VIEW (view), pull);
}

static gboolean
apply_cb (gpointer data)
{
  Pending    *pending = data;
  GtkWidget  *window = pending->window;
  const char *state = pending->state;

  if (g_str_equal (state, "end-below"))
    hold_row (window, 4, PRIEL_SWIPE_SIDE_END, 0, 48);
  else if (g_str_equal (state, "end-armed"))
    hold_row (window, 4, PRIEL_SWIPE_SIDE_END, 0.5, 0);
  else if (g_str_equal (state, "start-armed"))
    hold_row (window, 2, PRIEL_SWIPE_SIDE_START, 0.5, 0);
  else if (g_str_equal (state, "pulling"))
    hold_pull (window, 48);
  else if (g_str_equal (state, "armed"))
    hold_pull (window, 200);

  g_object_remove_weak_pointer (G_OBJECT (window), (gpointer *) &pending->window);
  g_free (pending->state);
  g_free (pending);

  return G_SOURCE_REMOVE;
}

gboolean
priel_demo_states_apply (GtkWidget  *window,
                         const char *state)
{
  static const char *const names[] = { "end-below", "end-armed", "start-armed", "pulling", "armed" };
  Pending                 *pending;

  if (!g_strv_contains (names, state))
    return FALSE;

  pending = g_new0 (Pending, 1);
  pending->window = window;
  pending->state = g_strdup (state);
  g_object_add_weak_pointer (G_OBJECT (window), (gpointer *) &pending->window);
  g_timeout_add (800, apply_cb, pending);

  return TRUE;
}
