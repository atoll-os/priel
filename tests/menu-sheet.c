/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielMenuSheet (docs/design/menu-sheet.md): what a menu becomes, how it follows its model and its
 * actions, and when an action runs. */

#include <adwaita.h>
#include <priel.h>

#include "priel-menu-sheet-private.h"
#include "priel-test-log.h"

typedef struct
{
  GtkWidget          *window;
  GtkWidget          *button;
  AdwDialog          *sheet;
  GMenu              *menu;
  GSimpleActionGroup *group;
  GString            *log;
} Fixture;

static void
spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
on_action (GSimpleAction *action, GVariant *parameter, gpointer data)
{
  Fixture         *f = data;
  g_autofree char *target = parameter ? g_variant_print (parameter, FALSE) : NULL;

  g_string_append_printf (f->log, "%s(%s)%s ", g_action_get_name (G_ACTION (action)), target ? target : "",
                          gtk_window_get_focus (GTK_WINDOW (f->window)) == f->button ? "focus" : "");
  if (g_action_get_state_type (G_ACTION (action))) {
    g_autoptr (GVariant) state = g_action_get_state (G_ACTION (action));

    g_simple_action_set_state (action, parameter ? parameter : g_variant_new_boolean (!g_variant_get_boolean (state)));
  }
}

static GSimpleAction *
add_action (Fixture *f, GActionMap *map, const char *name, const char *type, GVariant *state)
{
  g_autoptr (GSimpleAction) action = NULL;
  g_autoptr (GVariantType) t = type ? g_variant_type_new (type) : NULL;

  action = state ? g_simple_action_new_stateful (name, t, state) : g_simple_action_new (name, t);
  g_signal_connect (action, "activate", G_CALLBACK (on_action), f);
  g_action_map_add_action (map, G_ACTION (action));
  return action;
}

static void
add_item (GMenu *menu, const char *label, const char *action, const char *attribute, const char *value)
{
  g_autoptr (GMenuItem) item = g_menu_item_new (label, action);

  if (attribute)
    g_menu_item_set_attribute (item, attribute, "s", value);
  g_menu_append_item (menu, item);
}

static void
fixture_init (Fixture *f)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  memset (f, 0, sizeof *f);
  f->log = g_string_new (NULL);
  f->menu = g_menu_new ();
  f->group = g_simple_action_group_new ();
  f->button = gtk_button_new_with_label ("Menu");
  gtk_box_append (GTK_BOX (box), gtk_button_new_with_label ("Other"));
  gtk_box_append (GTK_BOX (box), f->button);
  f->window = adw_application_window_new (NULL);
  adw_application_window_set_content (ADW_APPLICATION_WINDOW (f->window), box);
  gtk_window_set_default_size (GTK_WINDOW (f->window), 360, 740);
  add_action (f, G_ACTION_MAP (f->window), "about", NULL, NULL);
}

static void
fixture_open (Fixture *f)
{
  gtk_window_present (GTK_WINDOW (f->window));
  spin (200);
  gtk_widget_grab_focus (f->button);
  f->sheet = priel_menu_sheet_new (G_MENU_MODEL (f->menu));
  g_object_add_weak_pointer (G_OBJECT (f->sheet), (gpointer *) &f->sheet);
  priel_menu_sheet_add_action_group (PRIEL_MENU_SHEET (f->sheet), "doc", G_ACTION_GROUP (f->group));
  adw_dialog_present (f->sheet, f->button);
  spin (500);
}

static void
fixture_done (Fixture *f)
{
  gtk_window_destroy (GTK_WINDOW (f->window));
  spin (50);
  g_assert_null (f->sheet);
  g_object_unref (f->menu);
  g_object_unref (f->group);
  g_string_free (f->log, TRUE);
}

static void
collect (GtkWidget *widget, GPtrArray *rows)
{
  if (GTK_IS_LIST_BOX_ROW (widget) && gtk_widget_get_mapped (widget))
    g_ptr_array_add (rows, widget);
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c))
    collect (c, rows);
}

/* The rows of the page that is shown. */
static GPtrArray *
rows_of (Fixture *f)
{
  GPtrArray *rows = g_ptr_array_new ();

  collect (priel_menu_sheet_get_menu_box (PRIEL_MENU_SHEET (f->sheet)), rows);
  return rows;
}

static GtkWidget *
row_named (Fixture *f, const char *title)
{
  g_autoptr (GPtrArray) rows = rows_of (f);

  for (guint i = 0; i < rows->len; i++) {
    GtkWidget *row = g_ptr_array_index (rows, i);

    if (ADW_IS_ACTION_ROW (row) && g_str_equal (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row)), title))
      return row;
  }
  return NULL;
}

static GtkWidget *
mark_of (GtkWidget *widget)
{
  if (GTK_IS_CHECK_BUTTON (widget))
    return widget;
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c)) {
    GtkWidget *mark = mark_of (c);

    if (mark)
      return mark;
  }
  return NULL;
}

/* "[+x] title -disabled" for each row, "|" between lists. */
static char *
describe (Fixture *f)
{
  g_autoptr (GPtrArray) rows = rows_of (f);
  GString   *s = g_string_new (NULL);
  GtkWidget *list = NULL;

  for (guint i = 0; i < rows->len; i++) {
    GtkWidget *row = g_ptr_array_index (rows, i);
    GtkWidget *mark = mark_of (row);

    if (i > 0)
      g_string_append (s, gtk_widget_get_parent (row) == list ? "," : "|");
    list = gtk_widget_get_parent (row);
    if (mark)
      g_string_append (s, gtk_check_button_get_active (GTK_CHECK_BUTTON (mark)) ? "+" : "-");
    g_string_append (s, ADW_IS_ACTION_ROW (row) ? adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row)) : "custom");
    if (!gtk_widget_get_sensitive (row))
      g_string_append (s, "!");
  }
  return g_string_free (s, FALSE);
}

#define assert_menu(f, expected)        \
  G_STMT_START                          \
  {                                     \
    g_autofree char *is = describe (f); \
    g_assert_cmpstr (is, ==, expected); \
  }                                     \
  G_STMT_END

static void
activate (GtkWidget *row)
{
  g_assert_nonnull (row);
  g_signal_emit_by_name (row, "activate");
}

static void
test_items (void)
{
  Fixture f;
  g_autoptr (GMenu) view = g_menu_new ();
  g_autoptr (GMenu) hidden = g_menu_new ();
  g_autoptr (GMenu) spaced = g_menu_new ();
  g_autoptr (GMenuItem) section = NULL;

  fixture_init (&f);
  add_action (&f, G_ACTION_MAP (f.group), "open", NULL, NULL);
  g_simple_action_set_enabled (add_action (&f, G_ACTION_MAP (f.group), "cut", NULL, NULL), FALSE);
  add_action (&f, G_ACTION_MAP (f.group), "wrap", NULL, g_variant_new_boolean (TRUE));
  add_action (&f, G_ACTION_MAP (f.group), "sort", "s", g_variant_new_string ("name"));
  add_item (f.menu, "_Open", "doc.open", NULL, NULL);
  add_item (f.menu, "Cut", "doc.cut", NULL, NULL);
  add_item (f.menu, "Nobody", "doc.nobody", NULL, NULL);
  add_item (view, "Wrap", "doc.wrap", NULL, NULL);
  add_item (view, "Name", "doc.sort::name", NULL, NULL);
  add_item (view, "Size", "doc.sort::size", NULL, NULL);
  /* A target of another type than the action takes. */
  add_item (view, "Wrong", "doc.sort(1)", NULL, NULL);
  g_menu_append_section (f.menu, "View", G_MENU_MODEL (view));
  add_item (hidden, "Hidden", "doc.nobody", "hidden-when", "action-missing");
  add_item (hidden, "Hidden Cut", "doc.cut", "hidden-when", "action-disabled");
  g_menu_append_section (f.menu, "Nothing", G_MENU_MODEL (hidden));
  add_item (spaced, "Spaced", "open", NULL, NULL);
  add_item (spaced, "Cut Stays", "cut", "hidden-when", "action-missing");
  section = g_menu_item_new_section (NULL, G_MENU_MODEL (spaced));
  g_menu_item_set_attribute (section, "action-namespace", "s", "doc");
  g_menu_append_item (f.menu, section);
  add_item (f.menu, "About", "win.about", NULL, NULL);

  fixture_open (&f);
  assert_menu (&f, "_Open,Cut!,Nobody!|+Wrap,+Name,-Size,-Wrong!|Spaced,Cut Stays!|About");
  /* A thumb hits a row, and the first one has the focus. */
  g_assert_cmpint (gtk_widget_get_height (row_named (&f, "_Open")), >=, 48);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == row_named (&f, "_Open"));
  adw_dialog_close (f.sheet);
  spin (400);
  g_assert_cmpstr (f.log->str, ==, "");
  fixture_done (&f);
}

/* The sheet closes first, so the action finds the focus where it was, and it runs once. */
static void
test_runs_when_closed (void)
{
  Fixture f;

  fixture_init (&f);
  add_action (&f, G_ACTION_MAP (f.group), "sort", "s", g_variant_new_string ("name"));
  add_item (f.menu, "Size", "doc.sort::size", NULL, NULL);
  add_item (f.menu, "About", "win.about", NULL, NULL);
  fixture_open (&f);
  activate (row_named (&f, "Size"));
  spin (500);
  g_assert_cmpstr (f.log->str, ==, "sort('size')focus ");
  g_assert_null (f.sheet);

  g_string_truncate (f.log, 0);
  fixture_open (&f);
  assert_menu (&f, "+Size,About");
  activate (row_named (&f, "About"));
  spin (500);
  g_assert_cmpstr (f.log->str, ==, "about()focus ");
  fixture_done (&f);
}

/* The rows know the window's actions, and the window has the rows. */
static void
test_window_goes (void)
{
  Fixture    f;
  GtkWidget *window;

  fixture_init (&f);
  add_item (f.menu, "About", "win.about", NULL, NULL);
  fixture_open (&f);
  assert_menu (&f, "About");
  window = f.window;
  g_object_add_weak_pointer (G_OBJECT (window), (gpointer *) &window);
  fixture_done (&f);
  spin (100);
  g_assert_null (window);
}

/* A row that could not close the sheet is not run by what closes it later. */
static void
test_kept_open (void)
{
  Fixture f;

  fixture_init (&f);
  add_item (f.menu, "About", "win.about", NULL, NULL);
  fixture_open (&f);
  adw_dialog_set_can_close (f.sheet, FALSE);
  activate (row_named (&f, "About"));
  spin (300);
  g_assert_nonnull (f.sheet);
  adw_dialog_force_close (f.sheet);
  spin (500);
  g_assert_null (f.sheet);
  g_assert_cmpstr (f.log->str, ==, "");
  fixture_done (&f);
}

/* A menu that changes while it is open, on the first page and under a submenu. */
static void
test_follows (void)
{
  Fixture f;
  g_autoptr (GMenu) more = g_menu_new ();
  g_autoptr (GMenu) section = g_menu_new ();
  GSimpleAction *open, *wrap;

  fixture_init (&f);
  open = add_action (&f, G_ACTION_MAP (f.group), "open", NULL, NULL);
  wrap = add_action (&f, G_ACTION_MAP (f.group), "wrap", NULL, g_variant_new_boolean (FALSE));
  add_item (f.menu, "Open", "doc.open", NULL, NULL);
  g_menu_append_section (f.menu, NULL, G_MENU_MODEL (section));
  add_item (section, "Late", "doc.late", "hidden-when", "action-missing");
  add_item (more, "Wrap", "doc.wrap", NULL, NULL);
  g_menu_append_submenu (f.menu, "_More", G_MENU_MODEL (more));
  fixture_open (&f);
  assert_menu (&f, "Open|_More");

  g_simple_action_set_enabled (open, FALSE);
  assert_menu (&f, "Open!|_More");
  add_action (&f, G_ACTION_MAP (f.group), "late", NULL, g_variant_new_boolean (TRUE));
  spin (100);
  assert_menu (&f, "Open!|+Late|_More");
  add_item (section, "Later", "doc.late", NULL, NULL);
  spin (100);
  assert_menu (&f, "Open!|+Late,+Later|_More");

  activate (row_named (&f, "_More"));
  spin (500);
  assert_menu (&f, "-Wrap");
  g_assert_cmpstr (adw_navigation_page_get_title (adw_navigation_view_get_visible_page (priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f.sheet)))), ==, "More");
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == row_named (&f, "Wrap"));
  g_simple_action_set_state (wrap, g_variant_new_boolean (TRUE));
  assert_menu (&f, "+Wrap");
  g_action_map_remove_action (G_ACTION_MAP (f.group), "late");
  add_item (more, "Open", "doc.open", NULL, NULL);
  spin (100);
  assert_menu (&f, "+Wrap,Open!");
  /* The row that had the focus is gone; the new one has it. */
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == row_named (&f, "Wrap"));

  adw_navigation_view_pop (priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f.sheet)));
  spin (500);
  assert_menu (&f, "Open!|Later!|_More");
  /* The menu itself, and not only what is in it. */
  add_item (f.menu, "About", "win.about", NULL, NULL);
  spin (100);
  assert_menu (&f, "Open!|Later!|_More,About");
  activate (row_named (&f, "_More"));
  spin (500);
  activate (row_named (&f, "Wrap"));
  spin (500);
  g_assert_cmpstr (f.log->str, ==, "wrap()focus ");
  fixture_done (&f);
}

static int
height_of (Fixture *f)
{
  return gtk_widget_get_height (GTK_WIDGET (priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f->sheet))));
}

/* The sheet is as high as the page that is shown, also when that changes, and no wider for a long label. */
static void
test_height (void)
{
  Fixture f;
  g_autoptr (GMenu) more = g_menu_new ();
  int two, row;

  fixture_init (&f);
  for (int i = 0; i < 6; i++)
    add_item (more, "About", "win.about", NULL, NULL);
  g_menu_append_submenu (f.menu, "More", G_MENU_MODEL (more));
  add_item (f.menu, "About", "win.about", NULL, NULL);
  gtk_window_set_default_size (GTK_WINDOW (f.window), 599, 740);
  fixture_open (&f);
  two = height_of (&f);
  g_assert_cmpint (gtk_widget_get_width (GTK_WIDGET (priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f.sheet)))), ==, 360);

  add_item (f.menu, "A label that is a good deal longer than the sheet is wide", "win.about", NULL, NULL);
  add_item (f.menu, "About", "win.about", NULL, NULL);
  spin (300);
  g_assert_cmpint (gtk_widget_get_width (GTK_WIDGET (priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f.sheet)))), ==, 360);
  g_assert_cmpint (height_of (&f), >, two);
  g_menu_remove (f.menu, 2);
  spin (300);
  row = height_of (&f) - two;
  g_assert_cmpint (row, >=, 48);

  activate (row_named (&f, "More"));
  spin (700);
  g_assert_cmpint (height_of (&f), ==, two + 4 * row);
  adw_navigation_view_pop (priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f.sheet)));
  spin (700);
  g_assert_cmpint (height_of (&f), ==, two + row);
  adw_dialog_close (f.sheet);
  spin (400);
  fixture_done (&f);
}

/* What is seen of the sheet. The page in it keeps the larger height until the change is over. */
static int
seen_height (Fixture *f)
{
  return gtk_widget_get_height (gtk_widget_get_parent (GTK_WIDGET (priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f->sheet)))));
}

typedef struct
{
  int      last;
  int      largest; /* the largest step from one frame to the next */
  int      frames;  /* that changed the height */
  int      back;    /* that changed it the other way */
  int      sign;
  Fixture *f;
} Watch;

static gboolean
watch_cb (GtkWidget *widget G_GNUC_UNUSED, GdkFrameClock *clock G_GNUC_UNUSED, gpointer data)
{
  Watch *w = data;
  int    step = seen_height (w->f) - w->last;

  w->last += step;
  if (step) {
    w->frames++;
    w->back += step * w->sign < 0;
    w->largest = MAX (w->largest, ABS (step));
  }
  return G_SOURCE_CONTINUE;
}

/* Watches the height for MS after a change that goes SIGN, up or down. */
static Watch
watch (Fixture *f, int sign, guint ms)
{
  Watch w = { .last = seen_height (f), .sign = sign, .f = f };
  guint id = gtk_widget_add_tick_callback (f->window, watch_cb, &w, NULL);

  spin (ms);
  gtk_widget_remove_tick_callback (f->window, id);
  return w;
}

/* A page of another height: the sheet glides there while the page slides in, both ways. */
static void
test_height_glides (void)
{
  Fixture f;
  g_autoptr (GMenu) more = g_menu_new ();
  AdwNavigationView *view;
  Watch              w;
  int                full, small, capped;

  fixture_init (&f);
  add_item (more, "About", "win.about", NULL, NULL);
  g_menu_append_submenu (f.menu, "More", G_MENU_MODEL (more));
  for (int i = 0; i < 7; i++)
    add_item (f.menu, "About", "win.about", NULL, NULL);
  fixture_open (&f);
  view = priel_menu_sheet_get_navigation_view (PRIEL_MENU_SHEET (f.sheet));
  full = height_of (&f);

  activate (row_named (&f, "More"));
  w = watch (&f, -1, 700);
  small = height_of (&f);
  g_test_message ("%d to %d: %d frames, largest step %d, %d back", full, small, w.frames, w.largest, w.back);
  g_assert_cmpint (small, <, full - 300);
  g_assert_cmpint (w.back, ==, 0);
  g_assert_cmpint (w.frames, >=, 5);
  g_assert_cmpint (w.largest, <, (full - small) / 2);

  adw_navigation_view_pop (view);
  w = watch (&f, 1, 700);
  g_test_message ("%d to %d: %d frames, largest step %d, %d back", small, height_of (&f), w.frames, w.largest, w.back);
  g_assert_cmpint (height_of (&f), ==, full);
  g_assert_cmpint (w.back, ==, 0);
  g_assert_cmpint (w.frames, >=, 5);
  g_assert_cmpint (w.largest, <, (full - small) / 2);

  /* Back again on the way: it turns around where it is. */
  activate (row_named (&f, "More"));
  spin (60);
  g_assert_cmpint (seen_height (&f), <, full);
  g_assert_cmpint (seen_height (&f), >, small);
  adw_navigation_view_pop (view);
  w = watch (&f, 1, 700);
  g_test_message ("turned around: %d frames, largest step %d", w.frames, w.largest);
  g_assert_cmpint (seen_height (&f), ==, full);
  g_assert_cmpint (w.largest, <, (full - small) / 2);

  /* A sheet as high as the window allows, with room for a page that is smaller. */
  gtk_window_set_default_size (GTK_WINDOW (f.window), 360, 400);
  spin (400);
  capped = seen_height (&f);
  g_assert_cmpint (capped, <, full);
  add_item (f.menu, "About", "win.about", NULL, NULL);
  w = watch (&f, 1, 300);
  g_assert_cmpint (w.frames, ==, 0);
  g_assert_cmpint (height_of (&f), ==, capped);
  g_menu_remove (f.menu, 8);
  w = watch (&f, 1, 300);
  g_assert_cmpint (w.frames, ==, 0);
  activate (row_named (&f, "More"));
  w = watch (&f, -1, 700);
  g_assert_cmpint (w.back, ==, 0);
  g_assert_cmpint (w.largest, <, (capped - small) * 2 / 3);
  g_assert_cmpint (seen_height (&f), ==, small);
  adw_navigation_view_pop (view);
  spin (700);
  g_assert_cmpint (height_of (&f), ==, capped);
  gtk_window_set_default_size (GTK_WINDOW (f.window), 360, 740);
  spin (400);
  g_assert_cmpint (height_of (&f), ==, full);

  /* Without animations it is there at once. */
  g_object_set (gtk_widget_get_settings (f.window), "gtk-enable-animations", FALSE, NULL);
  activate (row_named (&f, "More"));
  w = watch (&f, -1, 200);
  g_assert_cmpint (height_of (&f), ==, small);
  g_assert_cmpint (w.frames, ==, 1);
  g_object_set (gtk_widget_get_settings (f.window), "gtk-enable-animations", TRUE, NULL);

  adw_dialog_close (f.sheet);
  spin (400);
  fixture_done (&f);
}

/* A label is text and never markup. GTK's warning about a bad entity would end the test. */
static void
test_markup_in_labels (void)
{
  Fixture f;
  g_autoptr (GMenu) section = g_menu_new ();
  g_autoptr (GMenu) more = g_menu_new ();

  fixture_init (&f);
  add_item (f.menu, "Safety & _Rights", "win.about", NULL, NULL);
  add_item (section, "<b>Bold</b>", "win.about", NULL, NULL);
  g_menu_append_section (f.menu, "Cut & <i>Paste</i>", G_MENU_MODEL (section));
  add_item (more, "Q&A", "win.about", NULL, NULL);
  g_menu_append_submenu (f.menu, "More & More", G_MENU_MODEL (more));
  fixture_open (&f);
  assert_menu (&f, "Safety & _Rights|<b>Bold</b>|More & More");
  activate (row_named (&f, "More & More"));
  spin (500);
  assert_menu (&f, "Q&A");
  adw_dialog_close (f.sheet);
  spin (400);
  fixture_done (&f);
}

/* The app's own widget stays the same one when the menu around it is built again. */
static void
test_custom_child (void)
{
  Fixture    f;
  GtkWidget *zoom = gtk_label_new ("Zoom");
  GtkWidget *row = adw_action_row_new ();

  fixture_init (&f);
  add_item (f.menu, NULL, NULL, "custom", "zoom");
  add_item (f.menu, NULL, NULL, "custom", "row");
  add_item (f.menu, NULL, NULL, "custom", "nobody");
  add_item (f.menu, "About", "win.about", NULL, NULL);
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), "Mine");
  fixture_open (&f);
  assert_menu (&f, "About");
  priel_menu_sheet_set_custom_child (PRIEL_MENU_SHEET (f.sheet), "zoom", zoom);
  priel_menu_sheet_set_custom_child (PRIEL_MENU_SHEET (f.sheet), "row", row);
  spin (100);
  assert_menu (&f, "custom,Mine,About");
  add_item (f.menu, "About Again", "win.about", NULL, NULL);
  spin (100);
  assert_menu (&f, "custom,Mine,About,About Again");
  g_assert_true (gtk_widget_get_mapped (zoom));
  g_assert_true (gtk_widget_get_mapped (row));
  priel_menu_sheet_set_custom_child (PRIEL_MENU_SHEET (f.sheet), "zoom", NULL);
  assert_menu (&f, "Mine,About,About Again");
  priel_menu_sheet_set_menu_model (PRIEL_MENU_SHEET (f.sheet), NULL);
  spin (100);
  assert_menu (&f, "");
  priel_menu_sheet_set_menu_model (PRIEL_MENU_SHEET (f.sheet), G_MENU_MODEL (f.menu));
  spin (100);
  assert_menu (&f, "Mine,About,About Again");
  adw_dialog_close (f.sheet);
  spin (400);
  fixture_done (&f);
}

#ifdef INJECT_PROGRAM
static void
exited_cb (GObject *source, GAsyncResult *result, gpointer done)
{
  g_assert_true (g_subprocess_wait_check_finish (G_SUBPROCESS (source), result, NULL));
  *(gboolean *) done = TRUE;
}

/* A key of the seat's keyboard. */
static void
press (const char *keysym)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GSubprocess) proc = g_subprocess_new (G_SUBPROCESS_FLAGS_NONE, &error, "python3", INJECT_PROGRAM, "--keys", keysym, NULL);
  gboolean done = FALSE;

  g_assert_no_error (error);
  g_subprocess_wait_async (proc, NULL, exited_cb, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  spin (200);
}

#define DOWN "0xff54"
#define UP "0xff52"
#define ESCAPE "0xff1b"
#define RETURN "0xff0d"

#define assert_focus(f, title) \
  g_assert_true (gtk_window_get_focus (GTK_WINDOW ((f)->window)) == row_named (f, title))

/* The first Down goes to the second row, Up and Down cross the lists, Escape goes back a page and then
 * closes the sheet without running anything. */
static void
test_keys (void)
{
  Fixture f;
  g_autoptr (GMenu) section = g_menu_new ();
  g_autoptr (GMenu) more = g_menu_new ();

  fixture_init (&f);
  add_item (f.menu, "One", "win.about", NULL, NULL);
  add_item (f.menu, "Next", "win.about", NULL, NULL);
  add_item (more, "Three", "win.about", NULL, NULL);
  g_menu_append_submenu (section, "More", G_MENU_MODEL (more));
  add_item (section, "Two", "win.about", NULL, NULL);
  g_menu_append_section (f.menu, NULL, G_MENU_MODEL (section));
  fixture_open (&f);
  assert_focus (&f, "One");
  press (DOWN);
  assert_focus (&f, "Next");
  press (DOWN);
  assert_focus (&f, "More");
  press (UP);
  assert_focus (&f, "Next");
  press (DOWN);
  press (RETURN);
  spin (500);
  assert_menu (&f, "Three");
  assert_focus (&f, "Three");
  press (ESCAPE);
  spin (500);
  assert_menu (&f, "One,Next|More,Two");
  assert_focus (&f, "More");
  press (ESCAPE);
  spin (500);
  g_assert_null (f.sheet);
  g_assert_cmpstr (f.log->str, ==, "");
  fixture_done (&f);
}
#endif

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_func ("/menu-sheet/items", test_items);
  g_test_add_func ("/menu-sheet/runs-when-closed", test_runs_when_closed);
  g_test_add_func ("/menu-sheet/window-goes", test_window_goes);
  g_test_add_func ("/menu-sheet/kept-open", test_kept_open);
  g_test_add_func ("/menu-sheet/follows", test_follows);
  g_test_add_func ("/menu-sheet/custom-child", test_custom_child);
  g_test_add_func ("/menu-sheet/markup-in-labels", test_markup_in_labels);
  g_test_add_func ("/menu-sheet/height", test_height);
  g_test_add_func ("/menu-sheet/height-glides", test_height_glides);
#ifdef INJECT_PROGRAM
  g_test_add_func ("/menu-sheet/keys", test_keys);
#endif
  return g_test_run ();
}
