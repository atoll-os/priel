/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

/* Puts CHILD into DIALOG, which is WIDTH wide from then on and always as high as CHILD would like. */
void priel_dialog_fill (AdwDialog    *dialog,
                        GtkWidget    *child,
                        double        width,
                        AdwLengthUnit unit);

/* Takes the child out again. */
void priel_dialog_empty (AdwDialog *dialog);

G_END_DECLS
