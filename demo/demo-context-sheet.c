/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "demo-context-sheet.h"

/* The window has one breakpoint, for a wide window. */
static gboolean
is_narrow (GBinding *binding  G_GNUC_UNUSED,
           const GValue      *breakpoint,
           GValue            *narrow,
           gpointer user_data G_GNUC_UNUSED)
{
  g_value_set_boolean (narrow, g_value_get_object (breakpoint) == NULL);
  return TRUE;
}

static void
root_cb (GtkWidget *bin)
{
  GtkRoot  *root = gtk_widget_get_root (bin);
  GBinding *old = g_object_steal_data (G_OBJECT (bin), "narrow");

  if (old) {
    g_binding_unbind (old);
    g_object_unref (old);
  }
  if (ADW_IS_APPLICATION_WINDOW (root))
    g_object_set_data_full (G_OBJECT (bin), "narrow",
                            g_object_ref (g_object_bind_property_full (root, "current-breakpoint", bin, "sheet", G_BINDING_SYNC_CREATE,
                                                                       is_narrow, NULL, NULL, NULL)),
                            g_object_unref);
}

void
demo_context_sheet_follow_window (PrielContextBin *bin)
{
  g_signal_connect (bin, "notify::root", G_CALLBACK (root_cb), NULL);
  root_cb (GTK_WIDGET (bin));
}
