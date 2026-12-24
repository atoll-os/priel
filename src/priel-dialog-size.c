/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-dialog-size-private.h"

#include <math.h>

/* AdwDialog measures the height once, when it gets its child, and keeps it. With `follows-content-size`
 * it asks its child every time, but for the width too, and `content-width` no longer counts. So the
 * child is a bin that would like to have that width.
 *
 * A dialog also takes a new height at once. So the bin does not tell it: it goes on asking for the
 * height it has and lets that glide to the new one. */

/* AdwNavigationView's spring (docs/design/adwaita-vocabulary.md, "Springs"), so that the height and a page
 * that slides in arrive together. */
#define DAMPING 1.0
#define MASS 1.0
#define STIFFNESS 1000.0
/* Half a pixel is no longer seen. */
#define EPSILON 0.5

#define PRIEL_TYPE_DIALOG_SIZE (priel_dialog_size_get_type ())
G_DECLARE_FINAL_TYPE (PrielDialogSize, priel_dialog_size, PRIEL, DIALOG_SIZE, GtkWidget)

struct _PrielDialogSize
{
  GtkWidget parent_instance;

  GtkWidget    *child;
  double        wish;
  AdwLengthUnit unit;

  int           width;  /* the width the heights below belong to, or -1 before the first allocation */
  int           target; /* what the child would like */
  int           from;   /* where the change began */
  double        height; /* what the dialog is asked for */
  gboolean      changing;
  AdwAnimation *animation;
  guint         start_id;
};

G_DEFINE_FINAL_TYPE (PrielDialogSize, priel_dialog_size, GTK_TYPE_WIDGET)

/* The height the child would like. A navigation view counts the page that leaves too, for as long as it
 * is seen; what matters here is where it is going. */
static int
wanted_height (PrielDialogSize *self,
               int              width)
{
  GtkWidget *child = self->child;
  int        minimum, natural, page = 0;

  gtk_widget_measure (child, GTK_ORIENTATION_VERTICAL, width, &minimum, &natural, NULL, NULL);
  if (!ADW_IS_NAVIGATION_VIEW (child) || !adw_navigation_view_get_visible_page (ADW_NAVIGATION_VIEW (child)))
    return natural;
  gtk_widget_measure (GTK_WIDGET (adw_navigation_view_get_visible_page (ADW_NAVIGATION_VIEW (child))),
                      GTK_ORIENTATION_VERTICAL, width, NULL, &page, NULL, NULL);
  return page;
}

static gboolean
reduced_motion (PrielDialogSize *self)
{
  int value = 0;

  g_object_get (gtk_widget_get_settings (GTK_WIDGET (self)), "gtk-interface-reduced-motion", &value, NULL);
  return value == GTK_REDUCED_MOTION_REDUCE;
}

static void
height_cb (double           value,
           PrielDialogSize *self)
{
  self->height = value;
  gtk_widget_queue_resize (GTK_WIDGET (self));
}

static void
done_cb (PrielDialogSize *self)
{
  self->changing = FALSE;
  self->height = self->target;
  gtk_widget_queue_resize (GTK_WIDGET (self));
}

/* In the next frame, because an allocation must not ask for another one. */
static gboolean
start_cb (GtkWidget           *widget,
          GdkFrameClock *clock G_GNUC_UNUSED,
          gpointer data        G_GNUC_UNUSED)
{
  PrielDialogSize    *self = PRIEL_DIALOG_SIZE (widget);
  AdwSpringAnimation *spring = ADW_SPRING_ANIMATION (self->animation);
  gboolean            playing = adw_animation_get_state (self->animation) == ADW_ANIMATION_PLAYING;
  double              velocity = playing ? adw_spring_animation_get_velocity (spring) : 0;

  self->start_id = 0;
  adw_animation_pause (self->animation);
  if (reduced_motion (self)) {
    done_cb (self);
    return G_SOURCE_REMOVE;
  }
  adw_spring_animation_set_value_from (spring, self->height);
  adw_spring_animation_set_value_to (spring, self->target);
  adw_spring_animation_set_initial_velocity (spring, velocity);
  adw_animation_play (self->animation);
  return G_SOURCE_REMOVE;
}

/* The next allocation sets the height without a way there. */
static void
forget (PrielDialogSize *self)
{
  if (self->start_id)
    gtk_widget_remove_tick_callback (GTK_WIDGET (self), self->start_id);
  self->start_id = 0;
  adw_animation_pause (self->animation);
  self->changing = FALSE;
  self->width = -1;
}

static GtkSizeRequestMode
priel_dialog_size_get_request_mode (GtkWidget *widget G_GNUC_UNUSED)
{
  return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH;
}

static void
priel_dialog_size_measure (GtkWidget            *widget,
                           GtkOrientation        orientation,
                           int                   for_size,
                           int                  *minimum,
                           int                  *natural,
                           int *minimum_baseline G_GNUC_UNUSED,
                           int *natural_baseline G_GNUC_UNUSED)
{
  PrielDialogSize *self = PRIEL_DIALOG_SIZE (widget);

  if (!self->child)
    return;
  gtk_widget_measure (self->child, orientation, for_size, minimum, natural, NULL, NULL);
  if (orientation == GTK_ORIENTATION_HORIZONTAL) {
    *natural = MAX (*minimum, (int) round (adw_length_unit_to_px (self->unit, self->wish, gtk_widget_get_settings (widget))));
  } else if (self->width >= 0 && (for_size < 0 || for_size == self->width)) {
    *natural = (int) round (self->height);
    *minimum = MIN (*minimum, *natural);
  }
}

static void
priel_dialog_size_size_allocate (GtkWidget   *widget,
                                 int          width,
                                 int          height,
                                 int baseline G_GNUC_UNUSED)
{
  PrielDialogSize *self = PRIEL_DIALOG_SIZE (widget);
  int              minimum, natural, wanted;

  if (!self->child)
    return;

  wanted = wanted_height (self, width);
  if (self->width != width) {
    /* The first time, or the window has another width: nothing to glide from. */
    forget (self);
    self->width = width;
    self->height = self->target = wanted;
  } else if (self->target != wanted && height < (int) round (self->height) && height <= wanted) {
    /* As high as the window allows, before and after: nothing to see. */
    forget (self);
    self->width = width;
    self->height = self->target = wanted;
  } else if (self->target != wanted) {
    /* A dialog that is as high as its window allows starts from there. */
    self->height = MIN (self->height, height);
    self->from = (int) round (self->height);
    self->target = wanted;
    self->changing = TRUE;
    if (!self->start_id)
      self->start_id = gtk_widget_add_tick_callback (widget, start_cb, NULL, NULL);
  }

  /* On the way the child has the larger of both heights and is cut off below, so that nothing in it is
   * squeezed or scrolls. If the dialog may not be that high, it has the height that there is. */
  gtk_widget_measure (self->child, GTK_ORIENTATION_VERTICAL, width, &minimum, &natural, NULL, NULL);
  if (self->changing && height >= (int) round (self->height))
    height = MAX (height, MIN (natural, MAX (self->from, self->target)));
  gtk_widget_allocate (self->child, width, MAX (height, minimum), -1, NULL);
}

static void
priel_dialog_size_unmap (GtkWidget *widget)
{
  GTK_WIDGET_CLASS (priel_dialog_size_parent_class)->unmap (widget);
  forget (PRIEL_DIALOG_SIZE (widget));
}

static void
priel_dialog_size_dispose (GObject *object)
{
  PrielDialogSize *self = PRIEL_DIALOG_SIZE (object);

  if (self->animation)
    forget (self);
  g_clear_object (&self->animation);
  g_clear_pointer (&self->child, gtk_widget_unparent);
  G_OBJECT_CLASS (priel_dialog_size_parent_class)->dispose (object);
}

static void
priel_dialog_size_class_init (PrielDialogSizeClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = priel_dialog_size_dispose;
  widget_class->get_request_mode = priel_dialog_size_get_request_mode;
  widget_class->measure = priel_dialog_size_measure;
  widget_class->size_allocate = priel_dialog_size_size_allocate;
  widget_class->unmap = priel_dialog_size_unmap;
}

static void
priel_dialog_size_init (PrielDialogSize *self)
{
  AdwAnimationTarget *target = adw_callback_animation_target_new ((AdwAnimationTargetFunc) height_cb, self, NULL);

  self->width = -1;
  self->animation = adw_spring_animation_new (GTK_WIDGET (self), 0, 1, adw_spring_params_new (DAMPING, MASS, STIFFNESS), target);
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (self->animation), TRUE);
  adw_spring_animation_set_epsilon (ADW_SPRING_ANIMATION (self->animation), EPSILON);
  g_signal_connect_swapped (self->animation, "done", G_CALLBACK (done_cb), self);
  gtk_widget_set_overflow (GTK_WIDGET (self), GTK_OVERFLOW_HIDDEN);
}

void
priel_dialog_fill (AdwDialog    *dialog,
                   GtkWidget    *child,
                   double        width,
                   AdwLengthUnit unit)
{
  PrielDialogSize *self = g_object_new (PRIEL_TYPE_DIALOG_SIZE, NULL);

  self->wish = width;
  self->unit = unit;
  self->child = child;
  gtk_widget_set_parent (child, GTK_WIDGET (self));
  adw_dialog_set_follows_content_size (dialog, TRUE);
  adw_dialog_set_child (dialog, GTK_WIDGET (self));
}

void
priel_dialog_empty (AdwDialog *dialog)
{
  PrielDialogSize *self = PRIEL_DIALOG_SIZE (adw_dialog_get_child (dialog));

  g_clear_pointer (&self->child, gtk_widget_unparent);
  adw_dialog_set_child (dialog, NULL);
}
