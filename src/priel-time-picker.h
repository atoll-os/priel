/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#if !defined(_PRIEL_INSIDE) && !defined(PRIEL_COMPILATION)
#error "Only <priel.h> can be included directly."
#endif

#include <gtk/gtk.h>

#include "priel-macros.h"

G_BEGIN_DECLS

/**
 * PrielTimePickerMode:
 * @PRIEL_TIME_PICKER_MODE_TIME: a time of the day, from 0:00 to 23:59
 * @PRIEL_TIME_PICKER_MODE_DURATION: a length of time, up to 99 hours
 *
 * What a [class@Priel.TimePicker] chooses.
 */
typedef enum {
  PRIEL_TIME_PICKER_MODE_TIME,
  PRIEL_TIME_PICKER_MODE_DURATION,
} PrielTimePickerMode;

#define PRIEL_TYPE_TIME_PICKER_MODE (priel_time_picker_mode_get_type ())

PRIEL_API
GType priel_time_picker_mode_get_type (void) G_GNUC_CONST;

#define PRIEL_TYPE_TIME_PICKER (priel_time_picker_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielTimePicker, priel_time_picker, PRIEL, TIME_PICKER, GtkWidget)

PRIEL_API GtkWidget *priel_time_picker_new (void);

PRIEL_API int  priel_time_picker_get_seconds (PrielTimePicker *self);
PRIEL_API void priel_time_picker_set_seconds (PrielTimePicker *self,
                                              int              seconds);

PRIEL_API PrielTimePickerMode priel_time_picker_get_mode (PrielTimePicker *self);
PRIEL_API void                priel_time_picker_set_mode (PrielTimePicker    *self,
                                                          PrielTimePickerMode mode);

PRIEL_API gboolean priel_time_picker_get_show_seconds (PrielTimePicker *self);
PRIEL_API void     priel_time_picker_set_show_seconds (PrielTimePicker *self,
                                                       gboolean         show_seconds);

PRIEL_API gboolean priel_time_picker_get_twelve_hour (PrielTimePicker *self);
PRIEL_API void     priel_time_picker_set_twelve_hour (PrielTimePicker *self,
                                                      gboolean         twelve_hour);

PRIEL_API gboolean priel_time_picker_get_activates_default (PrielTimePicker *self);
PRIEL_API void     priel_time_picker_set_activates_default (PrielTimePicker *self,
                                                            gboolean         activates_default);

G_END_DECLS
