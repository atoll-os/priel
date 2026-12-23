/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The values and the typing table of docs/design/time-picker.md as vectors. */

#include <priel.h>

#include "priel-time-picker-private.h"

static const PrielTimeRange day = { 0, 23, 23, TRUE };
static const PrielTimeRange half_day = { 1, 12, 12, TRUE };
static const PrielTimeRange sixty = { 0, 59, 59, TRUE };
static const PrielTimeRange long_sixty = { 0, 59, 99, TRUE };
static const PrielTimeRange hundred = { 0, 99, 99, FALSE };

static void
test_typing (void)
{
  static const struct
  {
    const PrielTimeRange *range;
    int                   first, digit;
    PrielTimeTyped        result;
    int                   number;
  } table[] = {
    { &day, -1, 0, PRIEL_TIME_TYPED_MORE, 0 },
    { &day, -1, 2, PRIEL_TIME_TYPED_MORE, 2 },
    { &day, -1, 3, PRIEL_TIME_TYPED_DONE, 3 },
    { &day, -1, 7, PRIEL_TIME_TYPED_DONE, 7 },
    { &day, 0, 7, PRIEL_TIME_TYPED_DONE, 7 },
    { &day, 2, 3, PRIEL_TIME_TYPED_DONE, 23 },
    { &day, 2, 4, PRIEL_TIME_TYPED_REFUSED, -1 },
    { &half_day, -1, 1, PRIEL_TIME_TYPED_MORE, 1 },
    { &half_day, -1, 2, PRIEL_TIME_TYPED_DONE, 2 },
    { &half_day, 1, 2, PRIEL_TIME_TYPED_DONE, 12 },
    { &half_day, 1, 3, PRIEL_TIME_TYPED_REFUSED, -1 },
    { &half_day, 0, 0, PRIEL_TIME_TYPED_REFUSED, -1 },
    { &half_day, 0, 9, PRIEL_TIME_TYPED_DONE, 9 },
    { &sixty, -1, 5, PRIEL_TIME_TYPED_MORE, 5 },
    { &sixty, -1, 6, PRIEL_TIME_TYPED_DONE, 6 },
    { &sixty, 5, 9, PRIEL_TIME_TYPED_DONE, 59 },
    { &long_sixty, -1, 9, PRIEL_TIME_TYPED_MORE, 9 },
    { &long_sixty, 9, 0, PRIEL_TIME_TYPED_DONE, 90 },
    { &hundred, 9, 9, PRIEL_TIME_TYPED_DONE, 99 },
  };

  for (guint i = 0; i < G_N_ELEMENTS (table); i++) {
    int number = -1;

    g_test_message ("row %u", i);
    g_assert_cmpint (priel_time_type_digit (table[i].range, table[i].first, table[i].digit, &number), ==, table[i].result);
    g_assert_cmpint (number, ==, table[i].number);
  }
}

static void
test_steps (void)
{
  g_assert_cmpint (priel_time_range_step (&day, 23, 1), ==, 0);
  g_assert_cmpint (priel_time_range_step (&day, 0, -1), ==, 23);
  g_assert_cmpint (priel_time_range_step (&day, 6, -100), ==, 2);
  g_assert_cmpint (priel_time_range_step (&half_day, 12, 1), ==, 1);
  g_assert_cmpint (priel_time_range_step (&half_day, 1, -1), ==, 12);
  g_assert_cmpint (priel_time_range_step (&sixty, 55, 10), ==, 5);
  g_assert_cmpint (priel_time_range_step (&hundred, 95, 10), ==, 99);
  g_assert_cmpint (priel_time_range_step (&hundred, 3, -10), ==, 0);
}

#define AT(h, m, s) ((h) * 3600 + (m) * 60 + (s))

static void
test_values (void)
{
  const PrielTimePickerMode time = PRIEL_TIME_PICKER_MODE_TIME, duration = PRIEL_TIME_PICKER_MODE_DURATION;

  /* Every hour of the day there and back, in both clocks. */
  for (int hour = 0; hour < 24; hour++) {
    int seconds = AT (hour, 42, 7);
    int shown = priel_time_get_unit (seconds, PRIEL_TIME_HOURS, TRUE);

    g_assert_cmpint (shown, >=, 1);
    g_assert_cmpint (shown, <=, 12);
    g_assert_cmpint (priel_time_put_unit (AT (hour < 12 ? 5 : 17, 42, 7), PRIEL_TIME_HOURS, shown, time, TRUE), ==, seconds);
    g_assert_cmpint (priel_time_put_unit (0, PRIEL_TIME_HOURS, hour, time, FALSE), ==, AT (hour, 0, 0));
  }
  g_assert_cmpint (priel_time_get_unit (AT (0, 5, 0), PRIEL_TIME_HOURS, TRUE), ==, 12);
  g_assert_cmpint (priel_time_get_unit (AT (12, 5, 0), PRIEL_TIME_HOURS, TRUE), ==, 12);

  /* Minutes leave the hours and the hidden seconds alone. */
  g_assert_cmpint (priel_time_put_unit (AT (23, 59, 30), PRIEL_TIME_MINUTES, 0, time, FALSE), ==, AT (23, 0, 30));

  /* 90 minutes are 1:30, on top of what the hours say. */
  g_assert_cmpint (priel_time_put_unit (AT (0, 5, 0), PRIEL_TIME_MINUTES, 90, duration, FALSE), ==, AT (1, 30, 0));
  g_assert_cmpint (priel_time_put_unit (AT (2, 0, 10), PRIEL_TIME_MINUTES, 90, duration, FALSE), ==, AT (3, 30, 10));
  g_assert_cmpint (priel_time_put_unit (AT (0, 59, 0), PRIEL_TIME_SECONDS, 75, duration, FALSE), ==, AT (1, 0, 15));
  g_assert_cmpint (priel_time_put_unit (AT (99, 0, 0), PRIEL_TIME_MINUTES, 90, duration, FALSE), ==, AT (99, 59, 59));
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/time-picker-rules/typing", test_typing);
  g_test_add_func ("/time-picker-rules/steps", test_steps);
  g_test_add_func ("/time-picker-rules/values", test_values);
  return g_test_run ();
}
