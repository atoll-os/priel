#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Pascal Garber
# SPDX-License-Identifier: MIT
#
# gen-ref.py -- writes X.ui, X.ref.ui and X.ref.css for every row of the state table in
# docs/design/time-picker.md, the references from stock widgets only.
#
#   tests/reftests/time-picker/gen-ref.py
#
# The field is an AdwBin with the CSS name of an entry, the numbers are labels, and size groups keep
# an arrow over its number, so that no measured position is written down here.
# "numbers" is what stands from left to right in every language, "field" what gets the focus.

import os

HERE = os.path.dirname(os.path.abspath(__file__))

HEAD = '''<?xml version="1.0" encoding="UTF-8"?>
<!-- SPDX-FileCopyrightText: 2026 Pascal Garber -->
<!-- SPDX-License-Identifier: MIT -->
<!-- {state}: {what} -->
<interface>
'''

CSS = '''/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

/* docs/design/time-picker.md, "Geometry". .chosen is the number with the focus. */
.arrows { padding: 0 9px; } /* an entry's */
.number { font-size: 32pt; font-weight: 300; }
.chosen { background-color: color-mix(in srgb, var(--accent-bg-color) 30%, transparent); }
'''

STATES = [
    ('time', '19:06 on the 24-hour clock', ['19', '06'], None, None,
     {'seconds': 19 * 3600 + 6 * 60}),
    ('twelve-hour', '19:06 on the twelve-hour clock', ['07', '06'], 'pm', None,
     {'seconds': 19 * 3600 + 6 * 60, 'twelve-hour': 'True'}),
    ('duration', '1:30:00', ['01', '30', '00'], None, None,
     {'mode': 'duration', 'show-seconds': 'True', 'seconds': 5400}),
    ('focused', '19:06, the focus in the minutes', ['19', '06'], None, 1,
     {'seconds': 19 * 3600 + 6 * 60}),
]


class Out:
    def __init__(self):
        self.lines = []
        self.depth = 1

    def put(self, text):
        self.lines.append('  ' * self.depth + text)

    def prop(self, name, value):
        self.put(f'<property name="{name}">{value}</property>')

    def open(self, tag):
        self.put(f'<{tag}>')
        self.depth += 1

    def close(self, tag):
        self.depth -= 1
        self.put(f'</{tag}>')

    def label(self, kind, index, text, chosen=False):
        self.open(f'object class="GtkLabel" id="{kind}{index}"')
        self.prop('label', text)
        self.put('<attributes><attribute name="font-features" value="tnum"/></attributes>')
        self.put('<style><class name="number"/>' + ('<class name="chosen"/>' if chosen else '') + '</style>')
        self.close('object')


def arrows(out, numbers, icon):
    out.open('child')
    out.open('object class="GtkBox"')
    out.put('<style><class name="arrows"/></style>')
    for index in range(len(numbers)):
        if index:
            out.put(f'<child><object class="GtkBox" id="{icon}-gap{index}"/></child>')
        out.open('child')
        out.open(f'object class="AdwBin" id="{icon}-cell{index}"')
        out.open('property name="child"')
        out.open('object class="GtkButton"')
        out.prop('icon-name', icon)
        out.prop('halign', 'center')
        out.prop('can-focus', 'False')
        out.put('<style><class name="circular"/><class name="flat"/></style>')
        out.close('object')
        out.close('property')
        out.close('object')
        out.close('child')
    out.close('object')
    out.close('child')


def as_wide_as(out, kind, cell, indices):
    for index in indices:
        out.put('<object class="GtkSizeGroup"><property name="mode">horizontal</property><widgets>'
                f'<widget name="{kind}{index}"/><widget name="go-up-symbolic-{cell}{index}"/>'
                f'<widget name="go-down-symbolic-{cell}{index}"/></widgets></object>')


def reference(state, what, numbers, half, chosen):
    out = Out()
    out.open('object class="GtkBox" id="root"')
    out.prop('spacing', '6')
    out.prop('halign', 'center')
    out.prop('valign', 'center')
    out.open('child')
    out.open('object class="GtkBox" id="numbers"')
    out.prop('orientation', 'vertical')
    out.prop('spacing', '6')
    arrows(out, numbers, 'go-up-symbolic')
    out.open('child')
    out.open('object class="AdwBin" id="field"')
    out.prop('css-name', 'entry')
    out.open('property name="child"')
    out.open('object class="GtkBox"')
    for index, number in enumerate(numbers):
        if index:
            out.open('child')
            out.label('colon', index, '∶')
            out.close('child')
        out.open('child')
        out.label('number', index, number, index == chosen)
        out.close('child')
    out.close('object')
    out.close('property')
    out.close('object')
    out.close('child')
    arrows(out, numbers, 'go-down-symbolic')
    out.close('object')
    out.close('child')
    if half:
        out.open('child')
        out.open('object class="AdwToggleGroup"')
        out.prop('orientation', 'vertical')
        out.prop('valign', 'center')
        out.put('<style><class name="flat"/></style>')
        for name in ('am', 'pm'):
            out.open('child')
            out.open('object class="AdwToggle"')
            out.prop('name', name)
            out.prop('label', name.upper())
            out.close('object')
            out.close('child')
        out.prop('active-name', half)
        out.close('object')
        out.close('child')
    out.close('object')
    as_wide_as(out, 'number', 'cell', range(len(numbers)))
    as_wide_as(out, 'colon', 'gap', range(1, len(numbers)))
    return HEAD.format(state=state, what=what) + '\n'.join(out.lines) + '\n</interface>\n'


def widget(state, what, properties):
    out = Out()
    out.open('object class="PrielTimePicker" id="root"')
    for name, value in properties.items():
        out.prop(name, value)
    out.close('object')
    return HEAD.format(state=state, what=what) + '\n'.join(out.lines) + '\n</interface>\n'


for state, what, numbers, half, chosen, properties in STATES:
    for suffix, text in (('.ui', widget(state, what, properties)),
                         ('.ref.ui', reference(state, what, numbers, half, chosen)),
                         ('.ref.css', CSS)):
        with open(os.path.join(HERE, state + suffix), 'w', encoding='utf-8') as file:
            file.write(text)
