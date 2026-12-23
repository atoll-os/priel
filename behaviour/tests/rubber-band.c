/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include <glib.h>
#include <math.h>

#include "ebb-rubber-band.h"

/* With d = 0.1 × 72 the formula reduces to amount / (1 + amount × d). */
static void
test_hand_computed (void)
{
  const double d = 0.1 * 72;

  g_assert_cmpfloat_with_epsilon (ebb_rubber_band (0, d), 0.0, 1e-12);
  g_assert_cmpfloat_with_epsilon (ebb_rubber_band (0.5, d), 0.5 / 4.6, 1e-9);
  g_assert_cmpfloat_with_epsilon (ebb_rubber_band (1, d), 1 / 8.2, 1e-9);
  g_assert_cmpfloat_with_epsilon (ebb_rubber_band (10, d), 10.0 / 73.0, 1e-9);
  g_assert_cmpfloat_with_epsilon (ebb_rubber_band (100, d), 100.0 / 721.0, 1e-9);
}

static void
test_bounded (void)
{
  const double d = 0.1 * 72;
  double       amount, previous = -1;

  for (amount = 0; amount < 1e9; amount = amount * 1.5 + 0.25) {
    double out = ebb_rubber_band (amount, d);

    g_assert_cmpfloat (out, <, 10.0);
    g_assert_cmpfloat (out, <, 1 / d);
    g_assert_cmpfloat (out, >=, previous);
    previous = out;
  }
}

static void
test_zero_d (void)
{
  g_assert_cmpfloat (ebb_rubber_band (3, 0), ==, 3);
}

static void
test_inverse (void)
{
  const double d = 1.0 / 360;

  for (double amount = 0; amount < 5000; amount += 37)
    g_assert_cmpfloat_with_epsilon (ebb_rubber_band_inverse (ebb_rubber_band (amount, d), d), amount, 1e-6);
  g_assert_cmpfloat (ebb_rubber_band_inverse (3, 0), ==, 3);
  g_assert_true (isinf (ebb_rubber_band_inverse (360, d)));
  g_assert_true (isinf (ebb_rubber_band_inverse (400, d)));
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/ebb/rubber-band/hand-computed", test_hand_computed);
  g_test_add_func ("/ebb/rubber-band/bounded", test_bounded);
  g_test_add_func ("/ebb/rubber-band/zero-d", test_zero_d);
  g_test_add_func ("/ebb/rubber-band/inverse", test_inverse);
  return g_test_run ();
}
