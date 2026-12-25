/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "priel-context-bin.h"

#include <adwaita.h>

G_BEGIN_DECLS

/*
 * The test seam (docs/design/context-bin.md, "API"): reports what the bin holds and sets no state.
 */

/* The GtkPopoverBin the bin holds. */
GtkWidget *priel_context_bin_get_inner (PrielContextBin *self);
/* The popover, or NULL while the bin has no menu. */
GtkWidget *priel_context_bin_get_popover (PrielContextBin *self);
/* The row the bin marks, or NULL. */
GtkWidget *priel_context_bin_get_host (PrielContextBin *self);
/* Whether the last opening counted as a touch. */
gboolean priel_context_bin_get_last_touch (PrielContextBin *self);
/* How often the long-press haptic fired. */
guint priel_context_bin_get_haptic_count (PrielContextBin *self);
/* The open sheet, or NULL. */
AdwDialog *priel_context_bin_get_sheet_dialog (PrielContextBin *self);

G_END_DECLS
