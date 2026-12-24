/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielSelectionGesture on injected touch (bench/inject), plan P54: the display cases of the brief
 * and the vector rows V37, V38 and V39 to V42 of docs/design/touch-arbitration.md, plus the
 * sideways drift of C18 on a PrielSwipeBin row. Rows are 96 px tall from y = 0 on a 360 px list, so
 * the rows of the vectors are row 4 at (180,400), row 3 at (180,300) and row 5 at (180,500). Every
 * case is a test of its own: a second popup in one client takes mutter 51.1 down. */

#include <adwaita.h>
#include <priel.h>

#include "priel-context-bin-private.h"
#include "priel-selection-gesture-private.h"
#include "priel-swipe-bin-private.h"
#include "priel-test-inject.h"
#include "priel-test-log.h"
#include "ebb-long-press.h"

#define ROW_HEIGHT 96
#define N_ROWS 20
#define KEY_ESCAPE "0xff1b"

typedef enum {
  KIND_PLAIN,   /* a check and a label, and a button the row owns */
  KIND_CONTEXT, /* the row's content sits in a PrielContextBin */
  KIND_SWIPE,   /* the row is a PrielSwipeBin */
  KIND_EBB,     /* a context bin whose button has an EbbLongPress */
} Kind;

typedef struct
{
  GtkWidget             *window, *scroll, *list;
  PrielSelectionGesture *gesture;
  GtkWidget             *buttons[N_ROWS];
  GtkWidget             *bins[N_ROWS];
  guint                  activations;
  guint                  button_clicks;
  guint                  ebb_activations;
  gboolean               view;
  Kind                   kind;
} Fixture;

static void
require (gboolean ok)
{
  g_assert_true (ok);
}

static void
spin (guint ms)
{
  priel_test_inject_spin (ms);
}

static guint    n_selected (Fixture *f);
static gboolean active (Fixture *f);

static void
on_activated (Fixture *f)
{
  /* Seen once in a gate and in no rerun (docs/plan/v3/p99-gate-flakes.md, e): say who did it. */
  g_test_message ("activated %.0f ms after the start, main loop depth %d, %u selected, mode %d", g_test_timer_elapsed () * 1000,
                  g_main_depth (), n_selected (f), active (f));
  f->activations++;
}

static void
on_clicked (GtkButton *b G_GNUC_UNUSED,
            Fixture     *f)
{
  f->button_clicks++;
}

static void
on_ebb (EbbLongPress *lp G_GNUC_UNUSED,
        Fixture         *f)
{
  f->ebb_activations++;
}

static GtkWidget *
make_content (Fixture *f,
              guint    i)
{
  GtkWidget *grid = gtk_grid_new ();
  GtkWidget *label = gtk_label_new ("Row");
  GtkWidget *button = gtk_button_new_with_label ("Act");

  gtk_widget_set_size_request (grid, -1, ROW_HEIGHT);
  gtk_widget_set_hexpand (label, TRUE);
  gtk_widget_set_valign (button, GTK_ALIGN_CENTER);
  gtk_grid_attach (GTK_GRID (grid), priel_selection_check_new (), 0, 0, 1, 1);
  gtk_grid_attach (GTK_GRID (grid), label, 1, 0, 1, 1);
  gtk_grid_attach (GTK_GRID (grid), button, 2, 0, 1, 1);
  g_signal_connect (button, "clicked", G_CALLBACK (on_clicked), f);
  f->buttons[i] = button;
  if (f->kind == KIND_EBB)
    g_signal_connect (ebb_long_press_new (button, NULL), "activated", G_CALLBACK (on_ebb), f);
  return grid;
}

static void
setup_item (GtkListItemFactory *factory G_GNUC_UNUSED,
            GtkListItem                *item,
            gpointer data               G_GNUC_UNUSED)
{
  GtkWidget *grid = gtk_grid_new ();
  GtkWidget *label = gtk_label_new ("Row");

  gtk_widget_set_size_request (grid, -1, ROW_HEIGHT);
  gtk_widget_set_hexpand (label, TRUE);
  gtk_grid_attach (GTK_GRID (grid), priel_selection_check_new (), 0, 0, 1, 1);
  gtk_grid_attach (GTK_GRID (grid), label, 1, 0, 1, 1);
  gtk_list_item_set_child (item, grid);
}

static GMenuModel *
menu_model (void)
{
  GMenu *menu = g_menu_new ();

  g_menu_append (menu, "Select", "ctx.select");
  return G_MENU_MODEL (menu);
}

static void
fixture_init (Fixture *f,
              gboolean view,
              Kind     kind)
{
  static const GActionEntry entries[] = { { .name = "select" } };
  g_autoptr (GSimpleActionGroup) group = g_simple_action_group_new ();

  memset (f, 0, sizeof *f);
  g_test_timer_start ();
  f->view = view;
  f->kind = kind;
  g_object_set (gtk_settings_get_default (), "gtk-dnd-drag-threshold", 16, "gtk-enable-animations", TRUE, NULL);
  if (view) {
    GtkStringList      *strings = gtk_string_list_new (NULL);
    GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();

    for (guint i = 0; i < N_ROWS; i++)
      gtk_string_list_append (strings, "Row");
    g_signal_connect (factory, "setup", G_CALLBACK (setup_item), NULL);
    f->list = gtk_list_view_new (GTK_SELECTION_MODEL (gtk_multi_selection_new (G_LIST_MODEL (strings))), factory);
    g_signal_connect_swapped (f->list, "activate", G_CALLBACK (on_activated), f);
    gtk_list_view_set_single_click_activate (GTK_LIST_VIEW (f->list), TRUE);
  } else {
    f->list = gtk_list_box_new ();
    gtk_list_box_set_selection_mode (GTK_LIST_BOX (f->list), GTK_SELECTION_NONE);
    g_signal_connect_swapped (f->list, "row-activated", G_CALLBACK (on_activated), f);
    gtk_widget_add_css_class (f->list, "rich-list");
    gtk_widget_add_css_class (f->list, "flush-rows");
    for (guint i = 0; i < N_ROWS; i++) {
      GtkWidget *content = make_content (f, i);
      GtkWidget *row;

      switch (kind) {
      case KIND_CONTEXT:
      case KIND_EBB:
        f->bins[i] = priel_context_bin_new ();
        priel_context_bin_set_child (PRIEL_CONTEXT_BIN (f->bins[i]), content);
        priel_context_bin_set_menu_model (PRIEL_CONTEXT_BIN (f->bins[i]), menu_model ());
        row = f->bins[i];
        break;
      case KIND_SWIPE: {
        PrielSwipeAction *start = g_object_new (PRIEL_TYPE_SWIPE_ACTION, "title", "Mark", "icon-name",
                                                "mail-read-symbolic", "action-name", "ctx.select", NULL);

        f->bins[i] = g_object_new (PRIEL_TYPE_SWIPE_BIN, "child", content, "start-action", start, NULL);
        g_object_unref (start);
        row = f->bins[i];
        break;
      }
      default:
        row = content;
      }
      gtk_list_box_append (GTK_LIST_BOX (f->list), row);
    }
  }
  f->scroll = priel_scroll_view_new ();
  priel_scroll_view_set_child (PRIEL_SCROLL_VIEW (f->scroll), f->list);
  gtk_widget_set_vexpand (f->scroll, TRUE);
  gtk_widget_set_halign (f->scroll, GTK_ALIGN_START);
  gtk_widget_set_size_request (f->scroll, 360, -1);
  f->gesture = priel_selection_gesture_new ();
  priel_selection_gesture_set_list (f->gesture, f->list);

  f->window = gtk_window_new ();
  g_action_map_add_action_entries (G_ACTION_MAP (group), entries, G_N_ELEMENTS (entries), NULL);
  gtk_widget_insert_action_group (f->window, "ctx", G_ACTION_GROUP (group));
  gtk_window_set_child (GTK_WINDOW (f->window), f->scroll);
  gtk_window_fullscreen (GTK_WINDOW (f->window));
  gtk_window_present (GTK_WINDOW (f->window));
  for (int i = 0; i < 300 && !(gtk_widget_get_mapped (f->list) && gtk_widget_get_width (f->list) > 0); i++)
    spin (10);
  require (gtk_widget_get_mapped (f->list));
  spin (400);
}

static void
fixture_done (Fixture *f)
{
  g_object_unref (f->gesture);
  gtk_window_destroy (GTK_WINDOW (f->window));
  spin (50);
}

static double
adj_value (Fixture *f)
{
  return gtk_adjustment_get_value (priel_scroll_view_get_vadjustment (PRIEL_SCROLL_VIEW (f->scroll)));
}

static guint
n_selected (Fixture *f)
{
  return priel_selection_gesture_get_n_selected (f->gesture);
}

static gboolean
active (Fixture *f)
{
  return priel_selection_gesture_get_active (f->gesture);
}

static guint
haptics (Fixture *f,
         int      event)
{
  return priel_selection_gesture_get_haptic_count (f->gesture, event);
}

static gboolean
popover_mapped (Fixture *f)
{
  for (guint i = 0; i < N_ROWS; i++) {
    GtkWidget *pop = f->bins[i] && PRIEL_IS_CONTEXT_BIN (f->bins[i]) ? priel_context_bin_get_popover (PRIEL_CONTEXT_BIN (f->bins[i])) : NULL;

    if (pop && gtk_widget_get_mapped (pop))
      return TRUE;
  }
  return FALSE;
}

/* ---- traces ---- */

typedef struct
{
  GString *s;
  int      t;
} Trace;

static void
tr_sample (Trace *tr,
           int    t,
           double x,
           double y,
           int    id)
{
  g_string_append_printf (tr->s, "%d %.1f %.1f %d\n", t, x, y, id);
}

/* The finger rests at X Y for MS, 16 ms a sample, and the next call goes on from there. */
static void
tr_rest (Trace *tr,
         double x,
         double y,
         int    ms)
{
  for (int end = tr->t + ms; tr->t < end; tr->t += 16)
    tr_sample (tr, tr->t, x, y, 0);
}

static void
tr_move (Trace *tr,
         double x1,
         double y1,
         double x2,
         double y2,
         int    ms)
{
  int steps = ms / 8;

  for (int i = 0; i < steps; i++, tr->t += 8)
    tr_sample (tr, tr->t, x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps, 0);
}

static void
tr_up (Trace *tr,
       double x,
       double y)
{
  tr_sample (tr, tr->t, x, y, 0);
  tr->t += 16;
}

static int
by_time (gconstpointer a,
         gconstpointer b)
{
  return (int) (g_ascii_strtod (*(char **) a, NULL) - g_ascii_strtod (*(char **) b, NULL));
}

/* The injector takes the samples in time order. */
static char *
sorted (const char *body)
{
  g_auto (GStrv) rows = g_strsplit (body, "\n", -1);
  GPtrArray *list = g_ptr_array_new ();
  GString   *out = g_string_new ("");

  for (int i = 0; rows[i]; i++)
    if (*rows[i])
      g_ptr_array_add (list, rows[i]);
  g_ptr_array_sort (list, by_time);
  for (guint i = 0; i < list->len; i++)
    g_string_append_printf (out, "%s\n", (char *) g_ptr_array_index (list, i));
  g_ptr_array_free (list, TRUE);
  return g_string_free (out, FALSE);
}

static void
trace_file (const char *body)
{
  g_autofree char *path = g_build_filename (g_get_tmp_dir (), "priel-selection-display.trace", NULL);
  g_autofree char *all = g_strconcat ("# surface 360x740\n# format t_ms x y [touch_id]\n", body, NULL);

  g_assert_true (g_file_set_contents (path, all, -1, NULL));
  priel_test_inject_trace (path, 1200);
}

static void
rest_lift (double x,
           double y,
           int    ms)
{
  Trace tr = { g_string_new (""), 0 };

  tr_rest (&tr, x, y, ms);
  tr_up (&tr, x, y);
  trace_file (tr.s->str);
  g_string_free (tr.s, TRUE);
}

static void
tap_at (double x,
        double y)
{
  rest_lift (x, y, 64);
}

static void
inject_args (const char *a,
             const char *b)
{
  GError      *error = NULL;
  gboolean     done = FALSE;
  GSubprocess *proc = g_subprocess_new (G_SUBPROCESS_FLAGS_NONE, &error, "python3", INJECT_PROGRAM, a, b, NULL);

  g_assert_no_error (error);
  g_subprocess_wait_async (proc, NULL, priel_test_inject_flag, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_true (g_subprocess_get_successful (proc));
  spin (400);
  g_object_unref (proc);
}

static void
trace_from_dir (const char *name)
{
  g_autofree char *file = g_strdup_printf ("%s.trace", name);
  g_autofree char *path = g_build_filename (TRACE_DIR, file, NULL);

  priel_test_inject_trace (path, 1200);
}

static graphene_point_t
center (GtkWidget *w)
{
  graphene_rect_t b;

  g_assert_true (gtk_widget_compute_bounds (w, GTK_WIDGET (gtk_widget_get_root (w)), &b));
  return GRAPHENE_POINT_INIT (b.origin.x + b.size.width / 2, b.origin.y + b.size.height / 2);
}

/* ---- the brief's display cases ---- */

/* V39: a long press opens the mode with that row selected; the release activates nothing. */
static void
test_long_press_opens (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  rest_lift (180, 400, 700);
  g_assert_true (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, 1);
  g_assert_cmpuint (haptics (&f, EBB_HAPTIC_LONG_PRESS), ==, 1);
  g_assert_cmpuint (haptics (&f, EBB_HAPTIC_SELECTION), ==, 0);
  g_assert_cmpuint (f.activations, ==, 0);
  fixture_done (&f);
}

/* A press that moves past the drag threshold opens nothing and scrolls. */
static void
test_scroll_opens_nothing (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  trace_from_dir ("vertical-scroll");
  g_assert_false (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, 0);
  g_assert_cmpfloat (adj_value (&f), >, 100);
  g_assert_cmpuint (f.activations, ==, 0);
  fixture_done (&f);
}

/* The rows the finger passes from Y1 to Y2: the vectors name pixels, the rows' heights differ. */
static guint
rows_between (Fixture *f,
              double   y1,
              double   y2)
{
  guint n = 0;

  for (GtkWidget *c = gtk_widget_get_first_child (f->list); c; c = gtk_widget_get_next_sibling (c)) {
    graphene_rect_t b;

    if (gtk_widget_compute_bounds (c, f->list, &b) && b.origin.y + b.size.height > y1 && b.origin.y <= y2)
      n++;
  }
  return n;
}

/* V40: rest, then drag over rows: every row passed is selected, the list has not scrolled. */
static void
test_drag_selects (gconstpointer data)
{
  Fixture f;
  Trace   tr = { g_string_new (""), 0 };

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  tr_rest (&tr, 180, 300, 700);
  tr_move (&tr, 180, 300, 180, 490, 600);
  tr_up (&tr, 180, 490);
  trace_file (tr.s->str);
  g_string_free (tr.s, TRUE);
  g_assert_true (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, rows_between (&f, 300, 489));
  g_assert_cmpuint (n_selected (&f), >=, 2);
  g_assert_cmpfloat (adj_value (&f), ==, 0);
  g_assert_cmpuint (haptics (&f, EBB_HAPTIC_LONG_PRESS), ==, 1);
  g_assert_cmpuint (haptics (&f, EBB_HAPTIC_SELECTION), ==, n_selected (&f) - 1);
  g_assert_cmpuint (f.activations, ==, 0);
  fixture_done (&f);
}

/* The release after the entering long press activates no row, and the row stays selected. */
static void
test_release_activates_nothing (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  rest_lift (180, 220, 900);
  g_assert_true (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, 1);
  g_assert_cmpuint (f.activations, ==, 0);
  spin (300);
  g_assert_cmpuint (f.activations, ==, 0);
  fixture_done (&f);
}

/* A tap outside the mode still activates. */
static void
test_tap_outside_activates (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  tap_at (180, 400);
  g_assert_false (active (&f));
  g_assert_cmpuint (f.activations, ==, 1);
  g_assert_cmpuint (n_selected (&f), ==, 0);
  fixture_done (&f);
}

/* Escape leaves, and unselects. */
static void
test_escape_leaves (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  rest_lift (180, 400, 700);
  g_assert_true (active (&f));
  inject_args ("--keys", KEY_ESCAPE);
  g_assert_false (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, 0);
  fixture_done (&f);
}

/* A second finger changes nothing while the drag lasts, and acts on no row. */
static void
test_second_finger (gconstpointer data)
{
  Fixture f;
  Trace   tr = { g_string_new (""), 0 };

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  tr_rest (&tr, 180, 400, 700);
  tr_rest (&tr, 180, 400, 800);
  tr_up (&tr, 180, 400);
  /* The second finger taps row 1 from 900 to 964 ms, while the first still rests. */
  for (int t = 900; t <= 964; t += 16)
    g_string_append_printf (tr.s, "%d 100.0 150.0 1\n", t);
  {
    g_autofree char *all = sorted (tr.s->str);

    trace_file (all);
  }
  g_string_free (tr.s, TRUE);
  g_assert_true (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, 1);
  g_assert_cmpuint (f.activations, ==, 0);
  g_assert_cmpuint (f.button_clicks, ==, 0);
  fixture_done (&f);
}

/* A button in a row acts outside the mode and does not in it: the tap toggles the row. */
static void
test_button_in_row (gconstpointer data G_GNUC_UNUSED)
{
  Fixture          f;
  graphene_point_t p;

  fixture_init (&f, FALSE, KIND_PLAIN);
  p = center (f.buttons[4]);
  tap_at (p.x, p.y);
  g_assert_cmpuint (f.button_clicks, ==, 1);
  g_assert_false (active (&f));
  priel_selection_gesture_set_active (f.gesture, TRUE);
  spin (400);
  p = center (f.buttons[4]);
  tap_at (p.x, p.y);
  g_assert_cmpuint (f.button_clicks, ==, 1);
  g_assert_cmpuint (n_selected (&f), ==, 1);
  g_assert_true (active (&f));
  fixture_done (&f);
}

/* ---- arbitration ---- */

/* V41: in the mode, a drag without resting scrolls and the selection has not changed. */
static void
test_v41_scroll_in_mode (gconstpointer data)
{
  Fixture f;

  fixture_init (&f, GPOINTER_TO_INT (data), KIND_PLAIN);
  priel_selection_gesture_set_active (f.gesture, TRUE);
  spin (400);
  tap_at (180, 100);
  g_assert_cmpuint (n_selected (&f), ==, 1);
  trace_from_dir ("vertical-scroll");
  g_assert_cmpfloat (adj_value (&f), >, 100);
  g_assert_cmpuint (n_selected (&f), ==, 1);
  g_assert_true (active (&f));
  fixture_done (&f);
}

/* V42: a row inside a context bin: the bin's menu opens and the mode stays off. */
static void
test_v42_context_bin (gconstpointer data G_GNUC_UNUSED)
{
  Fixture f;

  fixture_init (&f, FALSE, KIND_CONTEXT);
  trace_file ("0 180 400\n900 180 400\n");
  g_assert_true (popover_mapped (&f));
  g_assert_false (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, 0);
  g_assert_cmpuint (f.activations, ==, 0);
  fixture_done (&f);
}

/* V37: a rest on a control with an EbbLongPress inside a context bin: one long press, no menu, no
 * click and no mode. */
static void
test_v37_ebb_long_press (gconstpointer data G_GNUC_UNUSED)
{
  Fixture          f;
  graphene_point_t p;

  fixture_init (&f, FALSE, KIND_EBB);
  p = center (f.buttons[4]);
  rest_lift (p.x, p.y, 700);
  g_assert_cmpuint (f.ebb_activations, ==, 1);
  g_assert_false (popover_mapped (&f));
  g_assert_false (active (&f));
  g_assert_cmpuint (f.button_clicks, ==, 0);
  fixture_done (&f);
}

/* V38: the same, on the row beside the control: the context bin's menu, the control's second action
 * has not fired. */
static void
test_v38_beside_control (gconstpointer data G_GNUC_UNUSED)
{
  Fixture f;

  fixture_init (&f, FALSE, KIND_EBB);
  rest_lift (120, 400, 700);
  g_assert_true (popover_mapped (&f));
  g_assert_cmpuint (f.ebb_activations, ==, 0);
  g_assert_false (active (&f));
  fixture_done (&f);
}

/* C18 on a PrielSwipeBin row: the long press opens the mode and the sideways drift that follows
 * moves nothing: the row's offset stays 0, the list does not scroll, the mode stays on. */
static void
test_swipe_bin_drift (gconstpointer data G_GNUC_UNUSED)
{
  Fixture f;
  Trace   tr = { g_string_new (""), 0 };

  fixture_init (&f, FALSE, KIND_SWIPE);
  tr_rest (&tr, 60, 300, 700);
  tr_move (&tr, 60, 300, 300, 300, 600);
  tr_up (&tr, 300, 300);
  trace_file (tr.s->str);
  g_string_free (tr.s, TRUE);
  g_assert_true (active (&f));
  g_assert_cmpuint (n_selected (&f), ==, 1);
  g_assert_cmpfloat (adj_value (&f), ==, 0);
  for (guint i = 0; i < N_ROWS; i++)
    g_assert_cmpint (priel_swipe_bin_get_offset (PRIEL_SWIPE_BIN (f.bins[i])), ==, 0);
  fixture_done (&f);
}

int
main (int   argc,
      char *argv[])
{
  static const struct
  {
    const char   *name;
    GTestDataFunc func;
    gboolean      both;
  } cases[] = {
    { "long-press-opens", test_long_press_opens, TRUE },
    { "scroll-opens-nothing", test_scroll_opens_nothing, TRUE },
    { "drag-selects", test_drag_selects, TRUE },
    { "release-activates-nothing", test_release_activates_nothing, TRUE },
    { "tap-outside-activates", test_tap_outside_activates, TRUE },
    { "escape-leaves", test_escape_leaves, TRUE },
    { "second-finger", test_second_finger, TRUE },
    { "button-in-row", test_button_in_row, FALSE },
    { "v41-scroll-in-mode", test_v41_scroll_in_mode, TRUE },
    { "v42-context-bin", test_v42_context_bin, FALSE },
    { "v37-ebb-long-press", test_v37_ebb_long_press, FALSE },
    { "v38-beside-control", test_v38_beside_control, FALSE },
    { "swipe-bin-drift", test_swipe_bin_drift, FALSE },
  };

  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    for (int v = 0; v < (cases[i].both ? 2 : 1); v++) {
      char *path = g_strdup_printf ("/selection-mode-display/%s/%s", cases[i].name, v ? "view" : "box");

      g_test_add_data_func (path, GINT_TO_POINTER (v), cases[i].func);
      g_free (path);
    }
  return g_test_run ();
}
