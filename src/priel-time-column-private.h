/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <gtk/gtk.h>

#include "ebb-haptics.h"

G_BEGIN_DECLS

/* One number of a PrielTimePicker: two digits that roll under a finger, take typed digits and are a
 * spin button to assistive technology. Not public. */

#define PRIEL_TYPE_TIME_COLUMN (priel_time_column_get_type ())
G_DECLARE_FINAL_TYPE (PrielTimeColumn, priel_time_column, PRIEL, TIME_COLUMN, GtkWidget)

typedef struct
{
  int      min;
  int      max;
  int      typed_max; /* the largest number typing accepts; a duration takes 90 minutes */
  gboolean wrap;
} PrielTimeRange;

typedef enum {
  PRIEL_TIME_TYPED_REFUSED,
  PRIEL_TIME_TYPED_MORE,
  PRIEL_TIME_TYPED_DONE,
} PrielTimeTyped;

/* docs/design/time-picker.md, "Typing". FIRST is the digit typed before, or -1. *NUMBER becomes the
 * number the digits make, which may still lie outside RANGE after a first digit. */
PrielTimeTyped priel_time_type_digit (const PrielTimeRange *range,
                                      int                   first,
                                      int                   digit,
                                      int                  *number);
/* VALUE moved by DELTA, wrapped or held at the range's ends. */
int priel_time_range_step (const PrielTimeRange *range,
                           int                   value,
                           int                   delta);

GtkWidget *priel_time_column_new (const char *name,
                                  gboolean    separator);
void       priel_time_column_set_range (PrielTimeColumn      *self,
                                        const PrielTimeRange *range);
int        priel_time_column_get_value (PrielTimeColumn *self);
void       priel_time_column_set_value (PrielTimeColumn *self,
                                        int              value);
/* FALSE when the end of the range refused it. */
gboolean priel_time_column_step (PrielTimeColumn *self,
                                 int              delta);
void     priel_time_column_type (PrielTimeColumn *self,
                                 const char      *text);
/* How much smaller than their full size the digits are drawn. All columns of a picker have the same;
 * it is set before they are allocated. */
void priel_time_column_set_scale (PrielTimeColumn *self,
                                  double           scale);
/* Takes the focus with the input method on, as a tap (EVENT, or NULL) does. */
gboolean priel_time_column_edit (PrielTimeColumn *self,
                                 GdkEvent        *event);
gboolean priel_time_column_is_editing (PrielTimeColumn *self);
/* Where the digits are, in the column's coordinates. */
void priel_time_column_get_digits (PrielTimeColumn *self,
                                   graphene_rect_t *bounds);

/* The test seam. */
gboolean priel_time_column_is_moving (PrielTimeColumn *self);
double   priel_time_column_get_offset (PrielTimeColumn *self);
guint    priel_time_column_get_refused_count (PrielTimeColumn *self);
guint    priel_time_column_get_haptic_count (PrielTimeColumn *self);
gboolean priel_time_column_press_key (PrielTimeColumn *self,
                                      guint            keyval);

G_END_DECLS
