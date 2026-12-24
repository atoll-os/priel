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

typedef enum {
  PRIEL_ADAPTIVE_PANE_PRESENTATION_SHEET,
  PRIEL_ADAPTIVE_PANE_PRESENTATION_DIALOG,
  PRIEL_ADAPTIVE_PANE_PRESENTATION_INLINE,
  PRIEL_ADAPTIVE_PANE_PRESENTATION_POPOVER,
} PrielAdaptivePanePresentation;

#define PRIEL_TYPE_ADAPTIVE_PANE_PRESENTATION (priel_adaptive_pane_presentation_get_type ())

PRIEL_API GType priel_adaptive_pane_presentation_get_type (void) G_GNUC_CONST;

#define PRIEL_TYPE_ADAPTIVE_PANE (priel_adaptive_pane_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielAdaptivePane, priel_adaptive_pane, PRIEL, ADAPTIVE_PANE, GtkWidget)

PRIEL_API GtkWidget *priel_adaptive_pane_new (void);

PRIEL_API GtkWidget *priel_adaptive_pane_get_child (PrielAdaptivePane *self);
PRIEL_API void       priel_adaptive_pane_set_child (PrielAdaptivePane *self,
                                                    GtkWidget         *child);

PRIEL_API PrielAdaptivePanePresentation priel_adaptive_pane_get_presentation (PrielAdaptivePane *self);
PRIEL_API void                          priel_adaptive_pane_set_presentation (PrielAdaptivePane            *self,
                                                                              PrielAdaptivePanePresentation presentation);

PRIEL_API GtkWidget *priel_adaptive_pane_get_content (PrielAdaptivePane *self);
PRIEL_API void       priel_adaptive_pane_set_content (PrielAdaptivePane *self,
                                                      GtkWidget         *content);

PRIEL_API const char *priel_adaptive_pane_get_title (PrielAdaptivePane *self);
PRIEL_API void        priel_adaptive_pane_set_title (PrielAdaptivePane *self,
                                                     const char        *title);

PRIEL_API gboolean priel_adaptive_pane_get_open (PrielAdaptivePane *self);
PRIEL_API void     priel_adaptive_pane_set_open (PrielAdaptivePane *self,
                                                 gboolean           open);

PRIEL_API GtkWidget *priel_adaptive_pane_get_initial_focus (PrielAdaptivePane *self);
PRIEL_API void       priel_adaptive_pane_set_initial_focus (PrielAdaptivePane *self,
                                                            GtkWidget         *widget);

PRIEL_API gboolean priel_adaptive_pane_get_pointing_to (PrielAdaptivePane *self,
                                                        GdkRectangle      *rect);
PRIEL_API void     priel_adaptive_pane_set_pointing_to (PrielAdaptivePane  *self,
                                                        const GdkRectangle *rect);

G_END_DECLS
