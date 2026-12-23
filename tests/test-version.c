/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include <glib.h>
#include <priel.h>

#include "ebb.h"

static void
test_version (void)
{
  g_assert_cmpuint (priel_get_major_version (), ==, PRIEL_MAJOR_VERSION);
  g_assert_cmpstr (PRIEL_VERSION_S, ==, "0.0.3");
}

static void
test_behaviour_layer (void)
{
  g_assert_cmpint (ebb_layer_version (), ==, 0);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/priel/version", test_version);
  g_test_add_func ("/ebb/layer-version", test_behaviour_layer);
  return g_test_run ();
}
