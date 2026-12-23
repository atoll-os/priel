/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielTimePicker and assistive technology (docs/design/time-picker.md, "Accessibility"). */

#include <adwaita.h>
#include <priel.h>

#include "priel-test-log.h"
#include "priel-time-picker-private.h"

static void
check (gpointer              accessible,
       GtkAccessibleProperty property,
       double                value)
{
  g_autofree char *error = gtk_test_accessible_check_property (GTK_ACCESSIBLE (accessible), property, value);

  g_assert_cmpstr (error, ==, NULL);
}

static void
check_name (gpointer    accessible,
            const char *name)
{
  g_autofree char *error = gtk_test_accessible_check_property (GTK_ACCESSIBLE (accessible), GTK_ACCESSIBLE_PROPERTY_LABEL, name);

  g_assert_cmpstr (error, ==, NULL);
}

static void
test_columns (void)
{
  PrielTimePicker *picker = g_object_ref_sink (PRIEL_TIME_PICKER (priel_time_picker_new ()));
  PrielTimeColumn *hours = priel_time_picker_get_column (picker, PRIEL_TIME_HOURS);
  PrielTimeColumn *minutes = priel_time_picker_get_column (picker, PRIEL_TIME_MINUTES);

  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (picker), GTK_ACCESSIBLE_ROLE_GROUP);
  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (hours), GTK_ACCESSIBLE_ROLE_SPIN_BUTTON);
  check_name (picker, "Time");
  check_name (hours, "Hours");
  check_name (minutes, "Minutes");
  check_name (priel_time_picker_get_column (picker, PRIEL_TIME_SECONDS), "Seconds");
  check_name (priel_time_picker_get_arrow (picker, PRIEL_TIME_HOURS, TRUE), "Increase Hours");
  check_name (priel_time_picker_get_arrow (picker, PRIEL_TIME_MINUTES, FALSE), "Decrease Minutes");

  priel_time_picker_set_seconds (picker, 19 * 3600 + 6 * 60);
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, 19);
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, 0);
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, 23);
  check (minutes, GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, 6);

  priel_time_picker_set_twelve_hour (picker, TRUE);
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, 7);
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, 1);
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, 12);

  priel_time_picker_set_mode (picker, PRIEL_TIME_PICKER_MODE_DURATION);
  check_name (picker, "Duration");
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, 19);
  check (hours, GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, 99);
  g_object_unref (picker);
}

/* What a screen reader sets is the person's change. */
static void
test_set_value (void)
{
  PrielTimePicker    *picker = g_object_ref_sink (PRIEL_TIME_PICKER (priel_time_picker_new ()));
  GtkAccessibleRange *hours = GTK_ACCESSIBLE_RANGE (priel_time_picker_get_column (picker, PRIEL_TIME_HOURS));

  g_assert_true (GTK_ACCESSIBLE_RANGE_GET_IFACE (hours)->set_current_value (hours, 21));
  g_assert_cmpint (priel_time_picker_get_seconds (picker), ==, 21 * 3600);
  g_assert_true (GTK_ACCESSIBLE_RANGE_GET_IFACE (hours)->set_current_value (hours, 77));
  g_assert_cmpint (priel_time_picker_get_seconds (picker), ==, 23 * 3600);
  g_object_unref (picker);
}

int
main (int   argc,
      char *argv[])
{
  g_setenv ("GTK_A11Y", "test", TRUE);
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/a11y-time-picker/columns", test_columns);
  g_test_add_func ("/a11y-time-picker/set-value", test_set_value);
  return g_test_run ();
}
