/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <adwaita.h>

#include "priel-adaptive-pane.h"

G_BEGIN_DECLS

/* The test seam. */
GtkWidget *priel_adaptive_pane_get_toolbar (PrielAdaptivePane *self);
GtkWidget *priel_adaptive_pane_get_close_button (PrielAdaptivePane *self);
AdwDialog *priel_adaptive_pane_get_dialog (PrielAdaptivePane *self);
GtkWidget *priel_adaptive_pane_get_popover (PrielAdaptivePane *self);

G_END_DECLS
