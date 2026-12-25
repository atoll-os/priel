/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-stylesheet-private.h"

#define SHEETS_KEY "priel-stylesheets"

static GtkCssProvider *
provider_for_display (GdkDisplay *display)
{
  GtkCssProvider *provider = g_object_get_data (G_OBJECT (display), "priel-css-provider");
  GtkSettings    *settings;

  if (provider)
    return provider;

  provider = gtk_css_provider_new ();
  settings = gtk_settings_get_for_display (display);

  /* A provider's media features start at "no preference". GTK binds only its own providers to
   * the settings, so without these the @media rules of the library never match. */
  g_object_bind_property (settings, "gtk-interface-color-scheme", provider, "prefers-color-scheme",
                          G_BINDING_SYNC_CREATE);
  g_object_bind_property (settings, "gtk-interface-contrast", provider, "prefers-contrast",
                          G_BINDING_SYNC_CREATE);
  g_object_bind_property (settings, "gtk-interface-reduced-motion", provider,
                          "prefers-reduced-motion", G_BINDING_SYNC_CREATE);

  gtk_style_context_add_provider_for_display (display, GTK_STYLE_PROVIDER (provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_THEME);
  g_object_set_data_full (G_OBJECT (display), "priel-css-provider", provider, g_object_unref);
  return provider;
}

void
priel_stylesheet_add (GdkDisplay *display,
                      const char *name)
{
  GHashTable     *sheets;
  GtkCssProvider *provider;
  GString        *all;
  GHashTableIter  iter;
  gpointer        key, value;
  char           *path;
  GBytes         *bytes;
  GError         *error = NULL;

  g_return_if_fail (GDK_IS_DISPLAY (display));

  sheets = g_object_get_data (G_OBJECT (display), SHEETS_KEY);
  if (!sheets) {
    sheets = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_bytes_unref);
    g_object_set_data_full (G_OBJECT (display), SHEETS_KEY, sheets, (GDestroyNotify) g_hash_table_unref);
  }
  if (g_hash_table_contains (sheets, name))
    return;
  /* Every sheet may read the named additions to Adwaita's vocabulary, and the classes for widgets that
   * are not Priel's come along with the first one. */
  if (g_str_equal (name, "tokens"))
    priel_stylesheet_add (display, "touch-targets");
  else if (!g_str_equal (name, "touch-targets"))
    priel_stylesheet_add (display, "tokens");

  path = g_strdup_printf ("/eu/jumplink/priel/stylesheet/%s.css", name);
  bytes = g_resources_lookup_data (path, G_RESOURCE_LOOKUP_FLAGS_NONE, &error);
  if (!bytes) {
    g_critical ("Priel: cannot load %s: %s", path, error->message);
    g_clear_error (&error);
    g_free (path);
    return;
  }
  g_free (path);
  g_hash_table_insert (sheets, g_strdup (name), bytes);

  /* One provider holds every sheet: it is loaded again from all of them. */
  all = g_string_new (NULL);
  g_hash_table_iter_init (&iter, sheets);
  while (g_hash_table_iter_next (&iter, &key, &value)) {
    gsize       size;
    const char *data = g_bytes_get_data (value, &size);

    g_string_append_len (all, data, size);
    g_string_append_c (all, '\n');
  }
  provider = provider_for_display (display);
  gtk_css_provider_load_from_string (provider, all->str);
  g_string_free (all, TRUE);
}
