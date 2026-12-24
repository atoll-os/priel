/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include "priel-pinned-header.h"

G_BEGIN_DECLS

/*
 * The test seam (docs/design/pinned-header.md, "API"): the scroll position is driven through the
 * public vertical adjustment, this reads back what the last allocation made of it.
 *
 * FALSE when nothing is pinned. START and END are the pinned section's, in items of the list's
 * model. OFFSET is the copy's y, from -HEIGHT to 0. HEIGHT is the copy's height.
 */
gboolean priel_pinned_header_get_pinned (PrielPinnedHeader *self,
                                         guint             *start,
                                         guint             *end,
                                         int               *offset,
                                         int               *height);

/* What the last drawing took back out of the pane's translation, px, down positive: the part of it
 * that belongs to the content and not to the viewport the strip holds its place against. */
double priel_pinned_header_get_carry (PrielPinnedHeader *self);

G_END_DECLS
