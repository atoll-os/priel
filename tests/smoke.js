// SPDX-FileCopyrightText: 2026 Pascal Garber
// SPDX-License-Identifier: MIT

import Adw from "gi://Adw?version=1";
import Gdk from "gi://Gdk?version=4.0";
import Gio from "gi://Gio?version=2.0";
import GObject from "gi://GObject?version=2.0";
import Gtk from "gi://Gtk?version=4.0";
import Priel from "gi://Priel?version=0";

print(`Priel ${Priel.VERSION_S}`);

Gtk.init();
const entry = new Priel.MessageEntry();
const bar = new Priel.ComposerBar();
if (!entry || !bar || !(bar.entry instanceof Priel.MessageEntry))
    throw new Error("Priel.MessageEntry or Priel.ComposerBar did not construct");
print("MessageEntry and ComposerBar construct");

const chip = new Priel.FilterChip({ label: "Unread" });
const pane = new Priel.AdaptivePane();
if (!chip || !pane || chip.label !== "Unread" || pane.presentation !== Priel.AdaptivePanePresentation.SHEET)
    throw new Error("Priel.FilterChip or Priel.AdaptivePane did not construct");
pane.presentation = Priel.AdaptivePanePresentation.POPOVER;
pane.set_pointing_to(new Gdk.Rectangle({ x: 1, y: 2, width: 3, height: 4 }));
const [pointing, rect] = pane.get_pointing_to();
if (!pointing || rect.width !== 3)
    throw new Error("Priel.AdaptivePane does not know what it points at");
print("FilterChip and AdaptivePane construct");

const time = new Priel.TimePicker({ mode: Priel.TimePickerMode.DURATION, seconds: 5400 });
time.show_seconds = true;
if (!time || time.seconds !== 5400 || Priel.TimeColumn)
    throw new Error("Priel.TimePicker did not construct, or its column is public");
print("TimePicker constructs");

const menu = new Gio.Menu();
menu.append("Open", "app.open");
const sheet = Priel.MenuSheet.new(menu);
sheet.title = "Harbour.odt";
sheet.add_action_group("doc", new Gio.SimpleActionGroup());
if (!(sheet instanceof Adw.Dialog) || sheet.menu_model !== menu)
    throw new Error("Priel.MenuSheet did not construct");
print("MenuSheet constructs");

// The expression is taken over, and one from a script works.
const letters = new Gtk.ClosureExpression(GObject.TYPE_STRING, item => item.string[0], null);
const strings = Gtk.StringList.new(["Anke", "Bente"]);
const header = new Priel.PinnedHeader();
header.child = new Gtk.ListView({ model: Gtk.NoSelection.new(strings) });
const sections = Priel.SectionSheet.new(header, letters);
if (!(sections instanceof Adw.Dialog) || sections.pinned_header !== header || !sections.expression)
    throw new Error("Priel.SectionSheet did not construct");
print("SectionSheet constructs");

const inset = new Priel.KeyboardInset({ window: new Gtk.Window() });
if (!inset || inset.inset !== 0 || !(inset.window instanceof Gtk.Window))
    throw new Error("Priel.KeyboardInset did not construct");
print("KeyboardInset constructs");

// The call has a name of its own: `open` is the property.
const model = new Gio.ListStore({ itemType: GObject.Object });
model.append(new GObject.Object());
const viewer = new Priel.MediaViewer();
viewer.bind_model(model, () => new Gtk.Label({ label: "picture" }));
viewer.open_at(0);
if (!viewer.open)
    throw new Error("Priel.MediaViewer did not open");
viewer.close();
if (viewer.open)
    throw new Error("Priel.MediaViewer did not close");
print("MediaViewer opens and closes");
