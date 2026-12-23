/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#pragma once

/*
 * The resistance beyond a range: libadwaita's AdwSwipeTracker formula, (1 - 1 / (1 + amount * d)) / d,
 * which never exceeds 1 / d. The caller passes d (libadwaita: 0.1 × the swipeable's distance) and
 * an amount >= 0; for d == 0 the limit, amount, is returned.
 */
double ebb_rubber_band (double amount,
                        double d);

/* The amount that shows as OUT: what a finger that catches the band goes on from. For an OUT the band
 * never reaches, 1 / d and more, it is infinite. */
double ebb_rubber_band_inverse (double out,
                                double d);
