/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* PrielSectionSheet (docs/design/section-sheet.md): its keys, how they follow the list, and where a
 * choice takes the list and the focus. */

#include "pinned-header-fixture.h"
#include "priel-section-sheet-private.h"
#include "priel-test-log.h"

/* The fixture's window is no AdwWindow, and a dialog over it would be a window of its own. CLAMP puts an
 * AdwClampScrollable between the scrolled window and the wrapper. */
static void
fixture_init (PinFixture *f, const guint *sizes, guint n, gboolean clamp)
{
  GtkWidget *window = adw_window_new ();

  pin_fixture_init (f, sizes, n, "rich-list");
  g_object_ref (f->scrolled);
  gtk_window_set_child (GTK_WINDOW (f->window), NULL);
  if (clamp) {
    GtkWidget *between = adw_clamp_scrollable_new ();

    g_object_ref (f->wrapper);
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (f->scrolled), NULL);
    adw_clamp_scrollable_set_child (ADW_CLAMP_SCROLLABLE (between), GTK_WIDGET (f->wrapper));
    g_object_unref (f->wrapper);
    gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (f->scrolled), between);
  }
  gtk_window_destroy (GTK_WINDOW (f->window));
  f->window = window;
  gtk_window_set_default_size (GTK_WINDOW (window), 360, 294);
  adw_window_set_content (ADW_WINDOW (window), f->scrolled);
  g_object_unref (f->scrolled);
  gtk_window_present (GTK_WINDOW (window));
  pin_spin (300);
}

static GtkWidget *
box_of (AdwDialog *sheet)
{
  return priel_section_sheet_get_key_box (PRIEL_SECTION_SHEET (sheet));
}

static const char *
text_of (GtkWidget *key)
{
  return gtk_label_get_label (GTK_LABEL (gtk_button_get_child (GTK_BUTTON (key))));
}

static char *
keys_of (AdwDialog *sheet)
{
  GString *text = g_string_new (NULL);

  for (GtkWidget *key = gtk_widget_get_first_child (box_of (sheet)); key; key = gtk_widget_get_next_sibling (key))
    g_string_append_printf (text, "%s%s", text->len ? " " : "", text_of (key));
  return g_string_free (text, FALSE);
}

static void
assert_keys (AdwDialog *sheet, const char *expected)
{
  g_autofree char *keys = keys_of (sheet);

  g_assert_cmpstr (keys, ==, expected);
}

static GtkWidget *
key_named (AdwDialog *sheet, const char *text)
{
  for (GtkWidget *key = gtk_widget_get_first_child (box_of (sheet)); key; key = gtk_widget_get_next_sibling (key)) {
    if (g_str_equal (text_of (key), text))
      return key;
  }
  g_error ("no key \"%s\"", text);
}

/* "s2 r0" is in section C. Section E has no name in the second test. */
static char *
letter_of (GtkStringObject *item, gpointer data)
{
  int section = atoi (gtk_string_object_get_string (item) + 1);

  if (data && section == 4)
    return NULL;
  return g_strdup_printf ("%c", 'A' + section);
}

static GtkExpression *
letter_expression (gpointer data)
{
  return gtk_cclosure_expression_new (G_TYPE_STRING, NULL, 0, NULL, G_CALLBACK (letter_of), data, NULL);
}

static AdwDialog *
open_sheet (PinFixture *f)
{
  AdwDialog *sheet = priel_section_sheet_new (f->wrapper, letter_expression (NULL));

  adw_dialog_present (sheet, GTK_WIDGET (f->list));
  pin_spin (400);
  return sheet;
}

static const char *
focused_row (PinFixture *f)
{
  GtkWidget *focus = gtk_window_get_focus (GTK_WINDOW (f->window));
  GtkWidget *child = focus ? gtk_widget_get_first_child (focus) : NULL;

  return GTK_IS_LABEL (child) ? gtk_label_get_label (GTK_LABEL (child)) : NULL;
}

static GtkWidget *
find_label (GtkWidget *widget, const char *text)
{
  if (GTK_IS_LABEL (widget) && gtk_widget_get_mapped (widget) && g_str_equal (gtk_label_get_label (GTK_LABEL (widget)), text))
    return widget;
  for (GtkWidget *c = gtk_widget_get_first_child (widget); c; c = gtk_widget_get_next_sibling (c)) {
    GtkWidget *label = find_label (c, text);

    if (label)
      return label;
  }
  return NULL;
}

/* How far below the top edge the header with TEXT is, or its pinned copy. */
static int
header_y (PinFixture *f, const char *text)
{
  GtkWidget      *label = find_label (f->scrolled, text);
  graphene_rect_t bounds;

  if (!label || !gtk_widget_compute_bounds (gtk_widget_get_parent (label), f->scrolled, &bounds))
    return G_MAXINT;
  return (int) bounds.origin.y;
}

static void
test_choice (gconstpointer data)
{
  static const char *const names[] = { "D", "B", "C", "A" };
  static const guint       starts[] = { 10, 2, 7, 0 };
  PinFixture               f;

  fixture_init (&f, NULL, 0, GPOINTER_TO_INT (data));
  for (guint i = 0; i < G_N_ELEMENTS (names); i++) {
    AdwDialog       *sheet = open_sheet (&f);
    g_autofree char *header = g_strdup_printf ("Section %s", names[i]);
    g_autofree char *row = g_strdup_printf ("s%c r0", '0' + names[i][0] - 'A');
    guint            start = 0;
    int              y;

    assert_keys (sheet, "A B C D E");
    g_assert_cmpstr (adw_dialog_get_title (sheet), ==, "Jump To");
    g_object_add_weak_pointer (G_OBJECT (sheet), (gpointer *) &sheet);
    g_signal_emit_by_name (key_named (sheet, names[i]), "clicked");
    pin_spin (600);
    g_assert_null (sheet);

    y = header_y (&f, header);
    g_test_message ("%s: at %d, focus on %s", names[i], y, focused_row (&f));
    g_assert_cmpint (y, ==, 0);
    if (priel_pinned_header_get_pinned (f.wrapper, &start, NULL, NULL, NULL))
      g_assert_cmpuint (start, ==, starts[i]);
    g_assert_cmpstr (focused_row (&f), ==, row);
  }
  pin_fixture_finish (&f);
}

/* The key of the section at the top has the focus. */
static void
test_opens_on_current (void)
{
  PinFixture f;
  AdwDialog *sheet;

  fixture_init (&f, NULL, 0, FALSE);
  sheet = open_sheet (&f);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == key_named (sheet, "A"));
  adw_dialog_force_close (sheet);
  pin_spin (400);

  /* The sheet was made before the list was scrolled. */
  sheet = priel_section_sheet_new (f.wrapper, letter_expression (NULL));
  priel_pinned_header_scroll_to_section (f.wrapper, 7);
  pin_spin (60);
  pin_scroll_to (&f, gtk_adjustment_get_value (f.adj) + 10);
  adw_dialog_present (sheet, GTK_WIDGET (f.list));
  pin_spin (400);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == key_named (sheet, "C"));

  /* Closed without a choice nothing moves. */
  {
    double value = gtk_adjustment_get_value (f.adj);

    adw_dialog_close (sheet);
    pin_spin (400);
    g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, value);
  }
  pin_fixture_finish (&f);
}

static void
keep_open_cb (AdwDialog *sheet G_GNUC_UNUSED, guint *attempts)
{
  (*attempts)++;
}

static void
test_follows_list (void)
{
  static const char *const added[] = { "s5 r0", NULL };
  PinFixture               f;
  AdwDialog               *sheet;
  GtkWidget               *key;
  double                   value;
  guint                    attempts = 0;

  fixture_init (&f, NULL, 0, FALSE);
  sheet = open_sheet (&f);
  gtk_widget_grab_focus (key_named (sheet, "C"));

  /* A section goes and one comes. The focus stays on its letter. */
  g_list_store_remove (f.store, 0);
  {
    g_autoptr (GtkStringList) list = gtk_string_list_new (added);

    g_list_store_append (f.store, list);
  }
  pin_spin (60);
  g_assert_true (gtk_window_get_focus (GTK_WINDOW (f.window)) == key_named (sheet, "C"));

  /* The app keeps it open. What closes it later is not the key. */
  adw_dialog_set_can_close (sheet, FALSE);
  g_signal_connect (sheet, "close-attempt", G_CALLBACK (keep_open_cb), &attempts);
  value = gtk_adjustment_get_value (f.adj);
  g_signal_emit_by_name (key_named (sheet, "D"), "clicked");
  pin_spin (60);
  g_assert_cmpuint (attempts, ==, 1);
  adw_dialog_force_close (sheet);
  pin_spin (400);
  g_assert_cmpfloat (gtk_adjustment_get_value (f.adj), ==, value);

  /* Rows come above between the choice and the jump: the key knows its item, not its place. */
  sheet = open_sheet (&f);
  key = key_named (sheet, "D");
  {
    static const char *const more[] = { "s1 a", "s1 b", "s1 c", NULL };
    g_autoptr (GtkStringList) list = g_list_model_get_item (G_LIST_MODEL (f.store), 0);

    gtk_string_list_splice (list, 0, 0, more);
  }
  g_signal_emit_by_name (key, "clicked");
  pin_spin (600);
  g_assert_cmpstr (focused_row (&f), ==, "s3 r0");
  g_assert_cmpint (header_y (&f, "Section D"), ==, 0);

  /* Another model, and no list at all. */
  sheet = open_sheet (&f);
  {
    guint sizes[] = { 1, 1 };
    g_autoptr (GtkSelectionModel) model = GTK_SELECTION_MODEL (gtk_no_selection_new (pin_make_model (&f, sizes, 2)));

    gtk_list_view_set_model (f.list, model);
    pin_spin (60);
  }
  assert_keys (sheet, "A B");
  gtk_list_view_set_model (f.list, NULL);
  pin_spin (60);
  assert_keys (sheet, "");
  priel_section_sheet_set_pinned_header (PRIEL_SECTION_SHEET (sheet), NULL);
  adw_dialog_force_close (sheet);
  pin_spin (400);
  pin_fixture_finish (&f);
}

/* 48 px keys, six next to each other in 360 px, a long name that is cut and not wider than the
 * sheet, and no key for a section without a name. */
static void
test_geometry (gconstpointer data)
{
  static const guint sizes[] = { 1, 1, 1, 1, 1, 1, 1, 1 };
  PinFixture         f;
  AdwDialog         *sheet;
  GtkWidget         *key;
  graphene_rect_t    bounds;
  int                per_line = 0;
  float              first = -1;

  gtk_widget_set_default_direction (GPOINTER_TO_INT (data) ? GTK_TEXT_DIR_RTL : GTK_TEXT_DIR_LTR);
  fixture_init (&f, sizes, G_N_ELEMENTS (sizes), FALSE);
  sheet = priel_section_sheet_new (f.wrapper, letter_expression (GINT_TO_POINTER (1)));
  assert_keys (sheet, "A B C D F G H");
  adw_dialog_present (sheet, GTK_WIDGET (f.list));
  pin_spin (400);

  key = key_named (sheet, "B");
  gtk_label_set_label (GTK_LABEL (gtk_button_get_child (GTK_BUTTON (key))), "WWW names that start with none of the letters");
  for (int percent = 200; percent >= 100; percent -= 100) {
    g_object_set (gtk_settings_get_default (), "gtk-xft-dpi", 96 * 1024 * percent / 100, NULL);
    pin_spin (300);
    for (key = gtk_widget_get_first_child (box_of (sheet)); key; key = gtk_widget_get_next_sibling (key)) {
      g_assert_true (gtk_widget_compute_bounds (key, f.window, &bounds));
      g_test_message ("%d %%, %s: %g,%g %gx%g", percent, text_of (key), bounds.origin.x, bounds.origin.y, bounds.size.width, bounds.size.height);
      g_assert_cmpfloat (bounds.size.width, >=, 48);
      g_assert_cmpfloat (bounds.size.height, >=, 48);
      g_assert_cmpfloat (bounds.origin.x, >=, 12);
      g_assert_cmpfloat (bounds.origin.x + bounds.size.width, <=, 348);
    }
  }

  gtk_label_set_label (GTK_LABEL (gtk_button_get_child (GTK_BUTTON (gtk_widget_get_next_sibling (gtk_widget_get_first_child (box_of (sheet)))))), "B");
  pin_spin (60);
  for (key = gtk_widget_get_first_child (box_of (sheet)); key; key = gtk_widget_get_next_sibling (key)) {
    g_assert_true (gtk_widget_compute_bounds (key, f.window, &bounds));
    if (first < 0)
      first = bounds.origin.y;
    per_line += G_APPROX_VALUE (bounds.origin.y, first, 0.5f);
  }
  g_assert_cmpint (per_line, ==, 6);
  adw_dialog_force_close (sheet);
  pin_spin (400);
  pin_fixture_finish (&f);
  gtk_widget_set_default_direction (GTK_TEXT_DIR_LTR);
}

static void
test_roles (void)
{
  PinFixture f;
  AdwDialog *sheet;

  fixture_init (&f, NULL, 0, FALSE);
  sheet = open_sheet (&f);
  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (key_named (sheet, "A")), GTK_ACCESSIBLE_ROLE_BUTTON);
  gtk_test_accessible_assert_role (GTK_ACCESSIBLE (sheet), GTK_ACCESSIBLE_ROLE_DIALOG);
  adw_dialog_force_close (sheet);
  pin_spin (400);
  pin_fixture_finish (&f);
}

/* Nothing to show: no header, or a header without a list. */
static void
test_without (void)
{
  g_autoptr (PrielPinnedHeader) header = g_object_ref_sink (PRIEL_PINNED_HEADER (priel_pinned_header_new ()));
  AdwDialog *sheet = g_object_ref_sink (priel_section_sheet_new (NULL, NULL));

  assert_keys (sheet, "");
  g_assert_null (priel_section_sheet_get_expression (PRIEL_SECTION_SHEET (sheet)));
  priel_section_sheet_set_pinned_header (PRIEL_SECTION_SHEET (sheet), header);
  g_assert_true (priel_section_sheet_get_pinned_header (PRIEL_SECTION_SHEET (sheet)) == header);
  assert_keys (sheet, "");
  g_object_unref (sheet);
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  priel_test_tolerate_headless_frame_timings ();
  adw_init ();
  g_test_add_data_func ("/section-sheet/choice/plain", GINT_TO_POINTER (0), test_choice);
  g_test_add_data_func ("/section-sheet/choice/clamped", GINT_TO_POINTER (1), test_choice);
  g_test_add_func ("/section-sheet/opens-on-current", test_opens_on_current);
  g_test_add_func ("/section-sheet/follows-list", test_follows_list);
  g_test_add_data_func ("/section-sheet/geometry/ltr", GINT_TO_POINTER (0), test_geometry);
  g_test_add_data_func ("/section-sheet/geometry/rtl", GINT_TO_POINTER (1), test_geometry);
  g_test_add_func ("/section-sheet/roles", test_roles);
  g_test_add_func ("/section-sheet/without", test_without);
  return g_test_run ();
}
