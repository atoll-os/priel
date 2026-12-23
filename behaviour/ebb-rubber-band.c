/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#include "ebb-rubber-band.h"

#include <math.h>

double
ebb_rubber_band (double amount,
                 double d)
{
  if (d == 0)
    return amount;

  return (1 - 1 / (1 + amount * d)) / d;
}

double
ebb_rubber_band_inverse (double out,
                         double d)
{
  if (out * d >= 1)
    return INFINITY;

  return out / (1 - out * d);
}
