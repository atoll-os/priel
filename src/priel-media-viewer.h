/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#pragma once

#if !defined(_PRIEL_INSIDE) && !defined(PRIEL_COMPILATION)
#error "Only <priel.h> can be included directly."
#endif

#include <adwaita.h>

#include "priel-macros.h"

G_BEGIN_DECLS

#define PRIEL_TYPE_MEDIA_VIEWER (priel_media_viewer_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielMediaViewer, priel_media_viewer, PRIEL, MEDIA_VIEWER, GtkWidget)

/**
 * PrielMediaViewerCreateWidgetFunc:
 * @item: (type GObject): the item of the model to show
 * @user_data: user data
 *
 * Makes the widget that shows one item of the model, as `GtkListBoxCreateWidgetFunc` does.
 *
 * Returns: (transfer full): the widget for @item
 */
typedef GtkWidget *(*PrielMediaViewerCreateWidgetFunc) (gpointer item,
                                                        gpointer user_data);

/**
 * PrielMediaViewerTileFunc:
 * @position: the position of the item
 * @rect: (out): where the thumbnail of the item is, in the viewer's coordinates
 * @user_data: user data
 *
 * Answers where the thumbnail an item grows out of and goes back into is.
 *
 * Returns: `FALSE` if there is none
 */
typedef gboolean (*PrielMediaViewerTileFunc) (guint            position,
                                              graphene_rect_t *rect,
                                              gpointer         user_data);

PRIEL_API GtkWidget  *priel_media_viewer_new (void);
PRIEL_API GListModel *priel_media_viewer_get_model (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_bind_model (PrielMediaViewer                *self,
                                                     GListModel                      *model,
                                                     PrielMediaViewerCreateWidgetFunc create_widget_func,
                                                     gpointer                         user_data,
                                                     GDestroyNotify                   user_data_free_func);
PRIEL_API void        priel_media_viewer_set_tile_func (PrielMediaViewer        *self,
                                                        PrielMediaViewerTileFunc tile_func,
                                                        gpointer                 user_data,
                                                        GDestroyNotify           user_data_free_func);
PRIEL_API void        priel_media_viewer_open_at (PrielMediaViewer *self,
                                                  guint             position);
PRIEL_API void        priel_media_viewer_close (PrielMediaViewer *self);
PRIEL_API gboolean    priel_media_viewer_get_open (PrielMediaViewer *self);
PRIEL_API guint       priel_media_viewer_get_position (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_position (PrielMediaViewer *self,
                                                       guint             position);
PRIEL_API GtkWidget  *priel_media_viewer_get_chrome (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_chrome (PrielMediaViewer *self,
                                                     GtkWidget        *chrome);
PRIEL_API const char *priel_media_viewer_get_caption (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_caption (PrielMediaViewer *self,
                                                      const char       *caption);
PRIEL_API double      priel_media_viewer_get_zoom (PrielMediaViewer *self);
PRIEL_API gboolean    priel_media_viewer_get_allow_mouse_drag (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_allow_mouse_drag (PrielMediaViewer *self,
                                                               gboolean          allow_mouse_drag);

G_END_DECLS
