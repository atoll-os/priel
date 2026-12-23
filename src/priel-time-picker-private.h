/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "priel-time-column-private.h"
#include "priel-time-picker.h"

G_BEGIN_DECLS

typedef enum {
  PRIEL_TIME_HOURS,
  PRIEL_TIME_MINUTES,
  PRIEL_TIME_SECONDS,
  PRIEL_TIME_N_COLUMNS
} PrielTimeUnit;

/* docs/design/time-picker.md, "Values": what the column UNIT shows of SECONDS, and SECONDS with
 * NUMBER in that column. */
int priel_time_get_unit (int           seconds,
                         PrielTimeUnit unit,
                         gboolean      twelve_hour);
int priel_time_put_unit (int                 seconds,
                         PrielTimeUnit       unit,
                         int                 number,
                         PrielTimePickerMode mode,
                         gboolean            twelve_hour);

/* The test seam. */
PrielTimeColumn *priel_time_picker_get_column (PrielTimePicker *self,
                                               PrielTimeUnit    unit);
GtkWidget       *priel_time_picker_get_field (PrielTimePicker *self);
GtkWidget       *priel_time_picker_get_arrow (PrielTimePicker *self,
                                              PrielTimeUnit    unit,
                                              gboolean         up);
GtkWidget       *priel_time_picker_get_half (PrielTimePicker *self);

G_END_DECLS
