/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "priel-keyboard-inset-private.h"

#include <adwaita.h>

/**
 * PrielKeyboardInset:
 *
 * Moves a window's bottom bar with the on-screen keyboard, where the shell says how the keys
 * move, and does nothing anywhere else.
 *
 * GTK has no API for the area the on-screen keyboard covers, and Wayland has no adopted
 * protocol for it. VibeOS's shell publishes it on the session bus as `vibeos.Shell`: the
 * property `KeyboardOverlap` (how much of the window in front the keys cover) and the signal
 * `KeyboardMotion` (from where to where the keys slide, when the slide started, how long it
 * lasts and on which curve). It does so only for an app whose desktop file says
 * `X-Vibeos-Keyboard=overlay`; for any other app the shell moves or fits the window itself.
 *
 * `PrielKeyboardInset` follows that interface for one window, the way Android's inset
 * animation works. While the keys slide, the [property@Priel.KeyboardInset:bottom-widget]
 * (a [class@Priel.ComposerBar], say) is translated on the window's frame clock, along the
 * shell's curve and from the shell's start time, so it moves with the keys and nothing is laid
 * out per frame. The layout changes once per slide: the bottom widget's bottom margin grows by
 * [property@Priel.KeyboardInset:inset] at the end of a slide in, and shrinks at the start of a
 * slide out, where the keys still cover what is uncovered. The
 * [property@Priel.KeyboardInset:scroller] keeps its distance from the end of its content
 * across that relayout, so a transcript scrolled to the newest message stays there. The
 * scroller is any widget with a vertical adjustment in a `vadjustment` property: a
 * [class@Gtk.ScrolledWindow], a [class@Priel.ScrollView] or a [iface@Gtk.Scrollable].
 *
 * A shell with `KeyboardOverlap` but without `KeyboardMotion` gets the inset as a jump. Without
 * `vibeos.Shell` on the bus (GNOME, Phosh, KDE, a desktop) the helper never touches the
 * widgets and the inset stays 0: the window gets whatever that shell does. The bus is bound
 * asynchronously and every failure leaves the helper in that state, quietly.
 *
 * Only an active window counts: the shell measures against the window in front.
 *
 * The app keeps the helper for as long as the window lives:
 *
 * ```c
 * PrielKeyboardInset *inset = priel_keyboard_inset_new (window);
 *
 * priel_keyboard_inset_set_bottom_widget (inset, composer);
 * priel_keyboard_inset_set_scroller (inset, transcript);
 * g_object_set_data_full (G_OBJECT (window), "keyboard-inset", inset, g_object_unref);
 * ```
 *
 * An app that lays out the space itself sets no bottom widget and listens to
 * `notify::inset`.
 */

#define SHELL_NAME "vibeos.Shell"
#define SHELL_PATH "/vibeos/Shell"
#define SHELL_INTERFACE "vibeos.Shell"

struct _PrielKeyboardInset
{
  GObject parent_instance;

  GtkWindow     *window;
  gboolean       assume_active;
  GtkWidget     *bottom;
  GtkWidget     *scroller;
  GtkAdjustment *adjustment; /* the scroller's vadjustment, followed if it is replaced */

  /* The D-Bus layer */
  GCancellable *cancellable;
  GDBusProxy   *proxy;
  gboolean      bound;
  gboolean      available;
  gboolean      motion_supported;
  guint         shell_overlap;
  guint         grace_id;

  /* The layout and the transform */
  int             inset;
  double          translation;
  int             base_margin;
  GtkCssProvider *css;
  double          anchor; /* the scroller's distance from its end, kept across a relayout */
  gboolean        anchoring;
  double          anchor_page;
  guint           anchor_tick_id;
  guint           anchor_frames;

  /* The running motion */
  gboolean moving;
  int      from;
  int      to;
  gint64   start;
  guint    duration;
  char    *curve;
  guint    tick_id;
};

G_DEFINE_FINAL_TYPE (PrielKeyboardInset, priel_keyboard_inset, G_TYPE_OBJECT)

enum {
  PROP_0,
  PROP_WINDOW,
  PROP_BOTTOM_WIDGET,
  PROP_SCROLLER,
  PROP_INSET,
  PROP_AVAILABLE,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

/* --- The curve ----------------------------------------------------------------------------- */

double
priel_keyboard_inset_ease (const char *curve,
                           double      t)
{
  GEnumClass *klass;
  GEnumValue *value;
  double      eased = t;

  t = CLAMP (t, 0.0, 1.0);
  if (!curve)
    return t;
  klass = g_type_class_ref (ADW_TYPE_EASING);
  value = g_enum_get_value_by_nick (klass, curve);
  eased = value ? adw_easing_ease (value->value, t) : t;
  g_type_class_unref (klass);
  return eased;
}

double
priel_keyboard_inset_edge_at (int         from,
                              int         to,
                              gint64      start,
                              guint       duration,
                              const char *curve,
                              gint64      now)
{
  double t;

  if (duration == 0)
    return to;
  t = (double) (now - start) / (duration * 1000.0);
  if (t <= 0)
    return from;
  if (t >= 1)
    return to;
  return from + (to - from) * priel_keyboard_inset_ease (curve, t);
}

/* --- Applying it to the widgets ------------------------------------------------------------ */

static gboolean
is_active (PrielKeyboardInset *self)
{
  /* Without a window (the state machine's tests) there is nothing to gate on. */
  return !self->window || self->assume_active || gtk_window_is_active (self->window);
}

static void
apply_translation (PrielKeyboardInset *self,
                   double              translation)
{
  char  number[G_ASCII_DTOSTR_BUF_SIZE];
  char *css;

  translation = round (translation * 100) / 100;
  if (translation == self->translation)
    return;
  self->translation = translation;
  if (!self->bottom)
    return;

  /* A translation is the bottom widget's CSS transform, so GTK only re-allocates that widget
   * with a new transform and the rest of the window keeps its layout. Its own provider keeps
   * the restyle to that widget: a display-wide one would restyle the whole window per frame.
   * gtk_style_context_add_provider() is the only per-widget provider GTK has. */
  if (!self->css) {
    self->css = gtk_css_provider_new ();
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_style_context_add_provider (gtk_widget_get_style_context (self->bottom),
                                    GTK_STYLE_PROVIDER (self->css),
                                    GTK_STYLE_PROVIDER_PRIORITY_USER);
    G_GNUC_END_IGNORE_DEPRECATIONS
  }
  if (translation == 0) {
    gtk_css_provider_load_from_string (self->css, "");
    return;
  }
  g_ascii_formatd (number, sizeof number, "%.2f", translation);
  css = g_strdup_printf ("* { transform: translateY(%spx); }", number);
  gtk_css_provider_load_from_string (self->css, css);
  g_free (css);
}

static void
adjustment_changed_cb (GtkAdjustment      *adjustment,
                       PrielKeyboardInset *self)
{
  double upper = gtk_adjustment_get_upper (adjustment);
  double page = gtk_adjustment_get_page_size (adjustment);

  if (!self->anchoring)
    return;
  gtk_adjustment_set_value (adjustment, MAX (0, upper - page - self->anchor));
  if (page != self->anchor_page)
    self->anchoring = FALSE;
}

/* The relayout lands within a frame or two; after that the scroller is the user's again, and
 * new content may move the end without the view following it. */
static gboolean
anchor_tick_cb (GtkWidget *widget    G_GNUC_UNUSED,
                GdkFrameClock *clock G_GNUC_UNUSED,
                gpointer             data)
{
  PrielKeyboardInset *self = data;

  if (self->anchoring && --self->anchor_frames > 0)
    return G_SOURCE_CONTINUE;
  self->anchoring = FALSE;
  self->anchor_tick_id = 0;
  return G_SOURCE_REMOVE;
}

static void
stop_anchoring (PrielKeyboardInset *self)
{
  if (self->anchor_tick_id && self->window)
    gtk_widget_remove_tick_callback (GTK_WIDGET (self->window), self->anchor_tick_id);
  self->anchor_tick_id = 0;
  self->anchoring = FALSE;
}

static void
anchor_scroller (PrielKeyboardInset *self)
{
  GtkAdjustment *adjustment;

  if (!self->adjustment)
    return;
  self->anchor_frames = 3;
  if (self->window && !self->anchor_tick_id)
    self->anchor_tick_id = gtk_widget_add_tick_callback (GTK_WIDGET (self->window),
                                                         anchor_tick_cb, self, NULL);
  adjustment = self->adjustment;
  self->anchor_page = gtk_adjustment_get_page_size (adjustment);
  self->anchor = MAX (0, gtk_adjustment_get_upper (adjustment) - self->anchor_page -
                             gtk_adjustment_get_value (adjustment));
  self->anchoring = TRUE;
}

static void
apply_inset (PrielKeyboardInset *self,
             int                 inset)
{
  inset = MAX (0, inset);
  if (inset == self->inset)
    return;
  anchor_scroller (self);
  self->inset = inset;
  if (self->bottom)
    gtk_widget_set_margin_bottom (self->bottom, MIN (G_MAXINT16, self->base_margin + inset));
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_INSET]);
}

/* --- The state machine --------------------------------------------------------------------- */

static void
stop_ticking (PrielKeyboardInset *self)
{
  if (self->tick_id && self->window)
    gtk_widget_remove_tick_callback (GTK_WIDGET (self->window), self->tick_id);
  self->tick_id = 0;
}

static void
jump (PrielKeyboardInset *self,
      int                 inset)
{
  self->moving = FALSE;
  stop_ticking (self);
  g_clear_handle_id (&self->grace_id, g_source_remove);
  apply_translation (self, 0);
  apply_inset (self, inset);
}

static gboolean
grace_cb (gpointer data)
{
  PrielKeyboardInset *self = data;

  self->grace_id = 0;
  if (!self->moving && is_active (self))
    jump (self, self->shell_overlap);
  return G_SOURCE_REMOVE;
}

static void
settle_later (PrielKeyboardInset *self)
{
  g_clear_handle_id (&self->grace_id, g_source_remove);
  self->grace_id = g_timeout_add (PRIEL_KEYBOARD_INSET_OVERLAP_GRACE_MS, grace_cb, self);
}

void
priel_keyboard_inset_advance (PrielKeyboardInset *self,
                              gint64              now)
{
  double covered;

  g_return_if_fail (PRIEL_IS_KEYBOARD_INSET (self));

  if (!self->moving)
    return;
  if (self->duration == 0 || now >= self->start + (gint64) self->duration * 1000) {
    self->moving = FALSE;
    stop_ticking (self);
    apply_translation (self, 0);
    apply_inset (self, MAX (0, self->to));
    /* An overlap that changed during the slide (the window resized) settles once it is over. */
    if (self->motion_supported && self->available && self->shell_overlap != (guint) self->inset)
      settle_later (self);
    return;
  }
  covered = MAX (0, priel_keyboard_inset_edge_at (self->from, self->to, self->start,
                                                  self->duration, self->curve, now));
  apply_translation (self, self->inset - covered);
}

static gboolean
tick_cb (GtkWidget *widget G_GNUC_UNUSED,
         GdkFrameClock    *clock,
         gpointer          data)
{
  PrielKeyboardInset *self = data;

  priel_keyboard_inset_advance (self, gdk_frame_clock_get_frame_time (clock));
  if (self->moving)
    return G_SOURCE_CONTINUE;
  self->tick_id = 0;
  return G_SOURCE_REMOVE;
}

void
priel_keyboard_inset_feed_motion (PrielKeyboardInset *self,
                                  int                 from,
                                  int                 to,
                                  gint64              start,
                                  guint               duration,
                                  const char         *curve)
{
  g_return_if_fail (PRIEL_IS_KEYBOARD_INSET (self));

  self->motion_supported = TRUE;
  if (!is_active (self))
    return;
  g_clear_handle_id (&self->grace_id, g_source_remove);

  /* The layout never reaches below what the keys cover at either end, so the one relayout of a
   * slide out happens at its start, under the keys, and that of a slide in at its end. A motion
   * that takes over a running one continues from the translation it finds. */
  apply_inset (self, MIN (self->inset, MIN (MAX (0, from), MAX (0, to))));
  self->moving = TRUE;
  self->from = from;
  self->to = to;
  self->start = start;
  self->duration = duration;
  g_free (self->curve);
  self->curve = g_strdup (curve);

  /* The slide began a frame or two before the signal came: the bottom widget goes where the
   * keys are now, in the same frame as the relayout above. */
  priel_keyboard_inset_advance (self, duration == 0 ? start : MAX (start, g_get_monotonic_time ()));
  if (self->moving && self->window && !self->tick_id)
    self->tick_id = gtk_widget_add_tick_callback (GTK_WIDGET (self->window), tick_cb, self, NULL);
}

void
priel_keyboard_inset_feed_overlap (PrielKeyboardInset *self,
                                   guint               overlap)
{
  g_return_if_fail (PRIEL_IS_KEYBOARD_INSET (self));

  self->shell_overlap = overlap;
  if (!is_active (self) || self->moving)
    return;
  /* A shell that announces its slides sends the overlap at the slide's start and the motion at
   * its first frame: wait for that, and take the overlap as a jump only if none comes. */
  if (self->motion_supported) {
    settle_later (self);
    return;
  }
  jump (self, overlap);
}

/* --- The D-Bus layer ----------------------------------------------------------------------- */

static void
set_available (PrielKeyboardInset *self,
               gboolean            available)
{
  if (available == self->available)
    return;
  self->available = available;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_AVAILABLE]);
}

static void
introspect_cb (GObject      *source,
               GAsyncResult *result,
               gpointer      data)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = NULL;
  g_autoptr (GDBusNodeInfo) node = NULL;
  PrielKeyboardInset *self;
  GDBusInterfaceInfo *iface;
  GDBusSignalInfo    *signal;
  const char         *xml;

  reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;
  self = data;
  if (!reply) {
    g_debug ("KeyboardInset: no introspection of %s: %s", SHELL_NAME, error->message);
    return;
  }
  g_variant_get (reply, "(&s)", &xml);
  node = g_dbus_node_info_new_for_xml (xml, NULL);
  iface = node ? g_dbus_node_info_lookup_interface (node, SHELL_INTERFACE) : NULL;
  signal = iface ? g_dbus_interface_info_lookup_signal (iface, "KeyboardMotion") : NULL;
  if (signal && signal->args) {
    guint n = 0;

    while (signal->args[n])
      n++;
    if (n == 5)
      self->motion_supported = TRUE;
  }
}

static void
owner_changed (PrielKeyboardInset *self)
{
  g_autofree char *owner = g_dbus_proxy_get_name_owner (self->proxy);
  g_autoptr (GVariant) overlap = NULL;

  self->motion_supported = FALSE;
  if (!owner) {
    set_available (self, FALSE);
    jump (self, 0);
    return;
  }
  set_available (self, TRUE);
  g_dbus_connection_call (g_dbus_proxy_get_connection (self->proxy), owner, SHELL_PATH,
                          "org.freedesktop.DBus.Introspectable", "Introspect", NULL,
                          G_VARIANT_TYPE ("(s)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, -1,
                          self->cancellable, introspect_cb, self);
  /* The keys may be up already: that is a state, not a slide. */
  overlap = g_dbus_proxy_get_cached_property (self->proxy, "KeyboardOverlap");
  if (overlap && g_variant_is_of_type (overlap, G_VARIANT_TYPE_UINT32)) {
    self->shell_overlap = g_variant_get_uint32 (overlap);
    if (is_active (self))
      jump (self, self->shell_overlap);
  }
}

static void
name_owner_cb (GObject *proxy      G_GNUC_UNUSED,
               GParamSpec *pspec   G_GNUC_UNUSED,
               PrielKeyboardInset *self)
{
  owner_changed (self);
}

static void
properties_changed_cb (GDBusProxy *proxy   G_GNUC_UNUSED,
                       GVariant           *changed,
                       GStrv invalidated   G_GNUC_UNUSED,
                       PrielKeyboardInset *self)
{
  guint overlap;

  if (g_variant_lookup (changed, "KeyboardOverlap", "u", &overlap))
    priel_keyboard_inset_feed_overlap (self, overlap);
}

static void
signal_cb (GDBusProxy *proxy   G_GNUC_UNUSED,
           const char *sender  G_GNUC_UNUSED,
           const char         *name,
           GVariant           *parameters,
           PrielKeyboardInset *self)
{
  const char *curve;
  gint32      from, to;
  gint64      start;
  guint32     duration;

  if (g_strcmp0 (name, "KeyboardMotion") != 0 ||
      !g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(iixus)")))
    return;
  g_variant_get (parameters, "(iixu&s)", &from, &to, &start, &duration, &curve);
  priel_keyboard_inset_feed_motion (self, from, to, start, duration, curve);
}

static void
proxy_ready_cb (GObject *source G_GNUC_UNUSED,
                GAsyncResult   *result,
                gpointer        data)
{
  g_autoptr (GError) error = NULL;
  GDBusProxy         *proxy = g_dbus_proxy_new_for_bus_finish (result, &error);
  PrielKeyboardInset *self;

  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;
  self = data;
  self->bound = TRUE;
  if (!proxy) {
    g_debug ("KeyboardInset: no session bus: %s", error->message);
    return;
  }
  self->proxy = proxy;
  g_signal_connect (proxy, "notify::g-name-owner", G_CALLBACK (name_owner_cb), self);
  g_signal_connect (proxy, "g-properties-changed", G_CALLBACK (properties_changed_cb), self);
  g_signal_connect (proxy, "g-signal", G_CALLBACK (signal_cb), self);
  owner_changed (self);
}

static void
active_cb (GtkWindow *window   G_GNUC_UNUSED,
           GParamSpec *pspec   G_GNUC_UNUSED,
           PrielKeyboardInset *self)
{
  /* The shell measures against the window in front: when this one is not, the keys are not
   * its; when it comes back in front, the last overlap is where they are. */
  if (!self->available)
    return;
  jump (self, is_active (self) ? (int) self->shell_overlap : 0);
}

static void
release_bottom (PrielKeyboardInset *self)
{
  if (!self->bottom) {
    /* The widget has gone and took the provider's place with it: the next one needs its own. */
    g_clear_object (&self->css);
    return;
  }
  if (self->css) {
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_style_context_remove_provider (gtk_widget_get_style_context (self->bottom),
                                       GTK_STYLE_PROVIDER (self->css));
    G_GNUC_END_IGNORE_DEPRECATIONS
    g_clear_object (&self->css);
  }
  gtk_widget_set_margin_bottom (self->bottom, self->base_margin);
  g_clear_weak_pointer (&self->bottom);
}

static void
release_adjustment (PrielKeyboardInset *self)
{
  stop_anchoring (self);
  if (!self->adjustment)
    return;
  g_signal_handlers_disconnect_by_data (self->adjustment, self);
  g_clear_object (&self->adjustment);
}

/* GtkScrolledWindow, PrielScrollView and every GtkScrollable name their vertical adjustment
 * `vadjustment`; that property is the one contract the helper needs. */
static GParamSpec *
find_vadjustment (GtkWidget *widget)
{
  GParamSpec *pspec = g_object_class_find_property (G_OBJECT_GET_CLASS (widget), "vadjustment");

  if (!pspec || !(pspec->flags & G_PARAM_READABLE) ||
      !g_type_is_a (pspec->value_type, GTK_TYPE_ADJUSTMENT))
    return NULL;
  return pspec;
}

static void
take_adjustment (PrielKeyboardInset *self)
{
  GtkAdjustment *adjustment = NULL;

  release_adjustment (self);
  if (!self->scroller)
    return;
  g_object_get (self->scroller, "vadjustment", &adjustment, NULL);
  self->adjustment = adjustment; /* g_object_get returned a reference */
  if (adjustment)
    g_signal_connect (adjustment, "changed", G_CALLBACK (adjustment_changed_cb), self);
}

static void
vadjustment_notify_cb (GtkWidget *scroller G_GNUC_UNUSED,
                       GParamSpec *pspec   G_GNUC_UNUSED,
                       PrielKeyboardInset *self)
{
  take_adjustment (self);
}

/* The scroller is not referenced; when it goes, its adjustment is let go with it. */
static void
scroller_gone_cb (gpointer       data,
                  GObject *where G_GNUC_UNUSED)
{
  PrielKeyboardInset *self = data;

  self->scroller = NULL;
  release_adjustment (self);
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_SCROLLER]);
}

static void
release_scroller (PrielKeyboardInset *self)
{
  release_adjustment (self);
  if (!self->scroller)
    return;
  g_signal_handlers_disconnect_by_data (self->scroller, self);
  g_object_weak_unref (G_OBJECT (self->scroller), scroller_gone_cb, self);
  self->scroller = NULL;
}

/* --- GObject ------------------------------------------------------------------------------- */

static void
priel_keyboard_inset_constructed (GObject *object)
{
  PrielKeyboardInset *self = PRIEL_KEYBOARD_INSET (object);

  G_OBJECT_CLASS (priel_keyboard_inset_parent_class)->constructed (object);

  if (self->window)
    g_signal_connect_object (self->window, "notify::is-active", G_CALLBACK (active_cb), self, 0);
  g_dbus_proxy_new_for_bus (G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START, NULL,
                            SHELL_NAME, SHELL_PATH, SHELL_INTERFACE, self->cancellable,
                            proxy_ready_cb, self);
}

static void
priel_keyboard_inset_dispose (GObject *object)
{
  PrielKeyboardInset *self = PRIEL_KEYBOARD_INSET (object);

  g_cancellable_cancel (self->cancellable);
  g_clear_handle_id (&self->grace_id, g_source_remove);
  stop_ticking (self);
  stop_anchoring (self);
  if (self->proxy)
    g_signal_handlers_disconnect_by_data (self->proxy, self);
  g_clear_object (&self->proxy);
  release_bottom (self);
  release_scroller (self);
  g_clear_weak_pointer (&self->window);

  G_OBJECT_CLASS (priel_keyboard_inset_parent_class)->dispose (object);
}

static void
priel_keyboard_inset_finalize (GObject *object)
{
  PrielKeyboardInset *self = PRIEL_KEYBOARD_INSET (object);

  g_clear_object (&self->cancellable);
  g_free (self->curve);

  G_OBJECT_CLASS (priel_keyboard_inset_parent_class)->finalize (object);
}

static void
priel_keyboard_inset_get_property (GObject    *object,
                                   guint       prop_id,
                                   GValue     *value,
                                   GParamSpec *pspec)
{
  PrielKeyboardInset *self = PRIEL_KEYBOARD_INSET (object);

  switch (prop_id) {
  case PROP_WINDOW:
    g_value_set_object (value, self->window);
    break;
  case PROP_BOTTOM_WIDGET:
    g_value_set_object (value, self->bottom);
    break;
  case PROP_SCROLLER:
    g_value_set_object (value, self->scroller);
    break;
  case PROP_INSET:
    g_value_set_int (value, self->inset);
    break;
  case PROP_AVAILABLE:
    g_value_set_boolean (value, self->available);
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_keyboard_inset_set_property (GObject      *object,
                                   guint         prop_id,
                                   const GValue *value,
                                   GParamSpec   *pspec)
{
  PrielKeyboardInset *self = PRIEL_KEYBOARD_INSET (object);

  switch (prop_id) {
  case PROP_WINDOW:
    g_set_weak_pointer (&self->window, g_value_get_object (value));
    break;
  case PROP_BOTTOM_WIDGET:
    priel_keyboard_inset_set_bottom_widget (self, g_value_get_object (value));
    break;
  case PROP_SCROLLER:
    priel_keyboard_inset_set_scroller (self, g_value_get_object (value));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
priel_keyboard_inset_class_init (PrielKeyboardInsetClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->constructed = priel_keyboard_inset_constructed;
  object_class->dispose = priel_keyboard_inset_dispose;
  object_class->finalize = priel_keyboard_inset_finalize;
  object_class->get_property = priel_keyboard_inset_get_property;
  object_class->set_property = priel_keyboard_inset_set_property;

  /**
   * PrielKeyboardInset:window:
   *
   * The window whose keyboard inset this is. The helper holds no reference on it.
   */
  props[PROP_WINDOW] = g_param_spec_object ("window", NULL, NULL, GTK_TYPE_WINDOW,
                                            G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY |
                                                G_PARAM_STATIC_STRINGS);

  /**
   * PrielKeyboardInset:bottom-widget:
   *
   * The widget that moves with the keys, usually the composer at the bottom of the window.
   *
   * While the keys slide it is translated; at a slide's end its bottom margin is the margin it
   * had when it was set plus [property@Priel.KeyboardInset:inset]. It gets that margin back
   * when it is unset.
   */
  props[PROP_BOTTOM_WIDGET] = g_param_spec_object ("bottom-widget", NULL, NULL, GTK_TYPE_WIDGET,
                                                   G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY |
                                                       G_PARAM_STATIC_STRINGS);

  /**
   * PrielKeyboardInset:scroller:
   *
   * The scrolling widget that keeps its distance from the end of its content when the inset
   * changes.
   *
   * Any widget with a readable `vadjustment` property of type [class@Gtk.Adjustment]: a
   * [class@Gtk.ScrolledWindow], a [class@Priel.ScrollView] or a [iface@Gtk.Scrollable]. A
   * replaced adjustment is followed. Setting a widget without one is a programmer error.
   */
  props[PROP_SCROLLER] = g_param_spec_object ("scroller", NULL, NULL, GTK_TYPE_WIDGET,
                                              G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY |
                                                  G_PARAM_STATIC_STRINGS);

  /**
   * PrielKeyboardInset:inset:
   *
   * How much of the window's bottom the layout leaves to the keys, in logical pixels.
   *
   * It changes once per slide of the keys, not on each frame, and is 0 wherever the shell does
   * not publish the keyboard's area.
   */
  props[PROP_INSET] = g_param_spec_int ("inset", NULL, NULL, 0, G_MAXINT, 0,
                                        G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY |
                                            G_PARAM_STATIC_STRINGS);

  /**
   * PrielKeyboardInset:available:
   *
   * Whether the shell publishes the keyboard's area on the session bus (`vibeos.Shell`).
   */
  props[PROP_AVAILABLE] = g_param_spec_boolean ("available", NULL, NULL, FALSE,
                                                G_PARAM_READABLE | G_PARAM_EXPLICIT_NOTIFY |
                                                    G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);
}

static void
priel_keyboard_inset_init (PrielKeyboardInset *self)
{
  self->cancellable = g_cancellable_new ();
}

/**
 * priel_keyboard_inset_new:
 * @window: the window to follow the keyboard for
 *
 * Creates a keyboard inset helper for @window and binds the session bus in the background.
 *
 * Returns: (transfer full): the new helper
 */
PrielKeyboardInset *
priel_keyboard_inset_new (GtkWindow *window)
{
  g_return_val_if_fail (GTK_IS_WINDOW (window), NULL);

  return g_object_new (PRIEL_TYPE_KEYBOARD_INSET, "window", window, NULL);
}

/**
 * priel_keyboard_inset_get_window:
 * @self: a keyboard inset helper
 *
 * Returns: (transfer none) (nullable): the window, or %NULL once it is gone
 */
GtkWindow *
priel_keyboard_inset_get_window (PrielKeyboardInset *self)
{
  g_return_val_if_fail (PRIEL_IS_KEYBOARD_INSET (self), NULL);

  return self->window;
}

/**
 * priel_keyboard_inset_get_bottom_widget:
 * @self: a keyboard inset helper
 *
 * Returns: (transfer none) (nullable): the widget that moves with the keys
 */
GtkWidget *
priel_keyboard_inset_get_bottom_widget (PrielKeyboardInset *self)
{
  g_return_val_if_fail (PRIEL_IS_KEYBOARD_INSET (self), NULL);

  return self->bottom;
}

/**
 * priel_keyboard_inset_set_bottom_widget:
 * @self: a keyboard inset helper
 * @widget: (nullable): the widget that moves with the keys
 *
 * Sets the widget that moves with the keys. See [property@Priel.KeyboardInset:bottom-widget].
 */
void
priel_keyboard_inset_set_bottom_widget (PrielKeyboardInset *self,
                                        GtkWidget          *widget)
{
  double translation;

  g_return_if_fail (PRIEL_IS_KEYBOARD_INSET (self));
  g_return_if_fail (!widget || GTK_IS_WIDGET (widget));

  if (widget == self->bottom)
    return;
  release_bottom (self);
  if (widget) {
    g_set_weak_pointer (&self->bottom, widget);
    self->base_margin = gtk_widget_get_margin_bottom (widget);
    if (self->inset)
      gtk_widget_set_margin_bottom (widget, MIN (G_MAXINT16, self->base_margin + self->inset));
    translation = self->translation;
    self->translation = 0;
    apply_translation (self, translation);
  }
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_BOTTOM_WIDGET]);
}

/**
 * priel_keyboard_inset_get_scroller:
 * @self: a keyboard inset helper
 *
 * Returns: (transfer none) (nullable): the scrolling widget kept at its distance from the end
 */
GtkWidget *
priel_keyboard_inset_get_scroller (PrielKeyboardInset *self)
{
  g_return_val_if_fail (PRIEL_IS_KEYBOARD_INSET (self), NULL);

  return self->scroller;
}

/**
 * priel_keyboard_inset_set_scroller:
 * @self: a keyboard inset helper
 * @scroller: (nullable): the scrolling widget to keep at its distance from the end
 *
 * Sets the scrolling widget that keeps its distance from the end of its content across a change
 * of the inset: any widget with a `vadjustment` property, see
 * [property@Priel.KeyboardInset:scroller].
 */
void
priel_keyboard_inset_set_scroller (PrielKeyboardInset *self,
                                   GtkWidget          *scroller)
{
  g_return_if_fail (PRIEL_IS_KEYBOARD_INSET (self));
  g_return_if_fail (!scroller || GTK_IS_WIDGET (scroller));
  g_return_if_fail (!scroller || find_vadjustment (scroller));

  if (scroller == self->scroller)
    return;
  release_scroller (self);
  self->scroller = scroller;
  if (scroller) {
    g_object_weak_ref (G_OBJECT (scroller), scroller_gone_cb, self);
    g_signal_connect (scroller, "notify::vadjustment", G_CALLBACK (vadjustment_notify_cb), self);
    take_adjustment (self);
  }
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_SCROLLER]);
}

/**
 * priel_keyboard_inset_get_inset:
 * @self: a keyboard inset helper
 *
 * Returns: the inset, see [property@Priel.KeyboardInset:inset]
 */
int
priel_keyboard_inset_get_inset (PrielKeyboardInset *self)
{
  g_return_val_if_fail (PRIEL_IS_KEYBOARD_INSET (self), 0);

  return self->inset;
}

/**
 * priel_keyboard_inset_get_available:
 * @self: a keyboard inset helper
 *
 * Returns: whether the shell publishes the keyboard's area
 */
gboolean
priel_keyboard_inset_get_available (PrielKeyboardInset *self)
{
  g_return_val_if_fail (PRIEL_IS_KEYBOARD_INSET (self), FALSE);

  return self->available;
}

double
priel_keyboard_inset_get_translation (PrielKeyboardInset *self)
{
  return self->translation;
}

gboolean
priel_keyboard_inset_get_moving (PrielKeyboardInset *self)
{
  return self->moving;
}

gboolean
priel_keyboard_inset_get_bound (PrielKeyboardInset *self)
{
  return self->bound;
}

GtkAdjustment *
priel_keyboard_inset_get_adjustment (PrielKeyboardInset *self)
{
  return self->adjustment;
}

gboolean
priel_keyboard_inset_get_motion_supported (PrielKeyboardInset *self)
{
  return self->motion_supported;
}

void
priel_keyboard_inset_assume_active (PrielKeyboardInset *self)
{
  self->assume_active = TRUE;
}
