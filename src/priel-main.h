/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#if !defined(_PRIEL_INSIDE) && !defined(PRIEL_COMPILATION)
#error "Only <priel.h> can be included directly."
#endif

#include <glib.h>

#include "priel-macros.h"

G_BEGIN_DECLS

PRIEL_API
void priel_init (void);

G_END_DECLS
