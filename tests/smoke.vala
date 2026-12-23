/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* The Vala bindings: the widgets that Vala apps use, constructed and called. */

void require (bool condition, string what) {
    if (!condition)
        error ("%s", what);
}

int main () {
    Adw.init ();

    var refresh = new Priel.RefreshView ();
    refresh.child = new Gtk.ScrolledWindow ();
    require (!refresh.refreshing, "RefreshView is at rest");

    var strings = new Gtk.StringList ({ "a", "b" });
    var header = new Priel.PinnedHeader ();
    header.set_child (new Gtk.ListView (new Gtk.NoSelection (strings), new Gtk.SignalListItemFactory ()));
    require (header.get_child () != null, "PinnedHeader has its list");

    var swipe = new Priel.SwipeBin ();
    swipe.child = new Gtk.Label ("row");
    require (swipe.child is Gtk.Label, "SwipeBin has its row");

    var context = new Priel.ContextBin ();
    context.child = new Gtk.Label ("row");
    require (context.child is Gtk.Label, "ContextBin has its row");

    var closed = 0;
    var viewer = new Priel.MediaViewer ();
    viewer.closed.connect (() => closed++);
    viewer.bind_model (strings, (item) => new Gtk.Label (((Gtk.StringObject) item).string));
    viewer.open_at (1);
    require (viewer.open && viewer.position == 1, "MediaViewer opened");
    viewer.close ();
    require (!viewer.open && closed == 1, "MediaViewer closed");

    return 0;
}
