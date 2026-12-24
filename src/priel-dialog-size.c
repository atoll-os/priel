/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-dialog-size-private.h"

#include <math.h>

/* AdwDialog measures the height once, when it gets its child, and keeps it. With `follows-content-size`
 * it asks its child every time, but for the width too, and `content-width` no longer counts. So the
 * child is a bin that would like to have that width. */

typedef struct
{
  double        width;
  AdwLengthUnit unit;
} Wish;

#define WISH "priel-dialog-width"

static GtkSizeRequestMode
request_mode (GtkWidget *widget G_GNUC_UNUSED)
{
  return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH;
}

static void
measure (GtkWidget     *widget,
         GtkOrientation orientation,
         int            for_size,
         int           *minimum,
         int           *natural,
         int           *minimum_baseline,
         int           *natural_baseline)
{
  GtkWidget  *child = adw_bin_get_child (ADW_BIN (widget));
  const Wish *wish = g_object_get_data (G_OBJECT (widget), WISH);

  if (child)
    gtk_widget_measure (child, orientation, for_size, minimum, natural, minimum_baseline, natural_baseline);
  if (orientation == GTK_ORIENTATION_HORIZONTAL)
    *natural = MAX (*minimum, (int) round (adw_length_unit_to_px (wish->unit, wish->width, gtk_widget_get_settings (widget))));
}

static void
allocate (GtkWidget *widget,
          int        width,
          int        height,
          int        baseline)
{
  GtkWidget *child = adw_bin_get_child (ADW_BIN (widget));

  if (child)
    gtk_widget_allocate (child, width, height, baseline, NULL);
}

void
priel_dialog_fill (AdwDialog    *dialog,
                   GtkWidget    *child,
                   double        width,
                   AdwLengthUnit unit)
{
  GtkWidget *bin = adw_bin_new ();
  Wish      *wish = g_new (Wish, 1);

  *wish = (Wish){ width, unit };
  g_object_set_data_full (G_OBJECT (bin), WISH, wish, g_free);
  gtk_widget_set_layout_manager (bin, gtk_custom_layout_new (request_mode, measure, allocate));
  adw_bin_set_child (ADW_BIN (bin), child);
  adw_dialog_set_follows_content_size (dialog, TRUE);
  adw_dialog_set_child (dialog, bin);
}

void
priel_dialog_empty (AdwDialog *dialog)
{
  adw_bin_set_child (ADW_BIN (adw_dialog_get_child (dialog)), NULL);
  adw_dialog_set_child (dialog, NULL);
}
