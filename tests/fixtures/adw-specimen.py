#!/usr/bin/env python3
"""A libadwaita window with the places the libadwaita sheet (ui/tools/gen-gtk-themes.py libadwaita_css, owner decision Q-26)
colours and rounds: a header bar with the window controls, a boxed list (a card) with a switch on, a check box and an entry
with selected text, a suggested and a plain button, a progress bar, a slider, a level bar, a selected tab, a link and a text in the
accent. Once drawn it prints "ACCENT-TEXT #rrggbb", the colour libadwaita gives a text in the accent, "FIELD x y width height", the
focused field's place in the window, then READY; it quits after argv[1] seconds (0: stays).

    adw-specimen.py SECONDS
    GF_SPECIMEN_SCHEME=dark adw-specimen.py SECONDS        the dark appearance
    GF_SPECIMEN_OWN=1 adw-specimen.py SECONDS              only the marks libadwaita gives a colour of its own
"""
import os
import sys

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, GLib, Gtk  # noqa: E402

SECONDS = float(sys.argv[1])
TITLE = "adw-specimen"


def marks(add):
    """What a horizon line draws (docs/design-system.md section 12.22): a progress bar, a slider and a level bar."""
    progress = Gtk.ProgressBar()
    progress.set_fraction(0.6)
    add(progress)
    scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0, 100, 1)
    scale.set_value(60)
    add(scale)
    level = Gtk.LevelBar()
    level.set_value(0.5)
    add(level)


def own_colours():
    """The marks libadwaita gives a colour of its own: over a picture, deep in it too, and for an error, a warning, a success."""
    box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
    over = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
    over.add_css_class("osd")
    marks(over.append)
    inner = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
    marks(inner.append)
    over.append(inner)
    box.append(over)
    for state in ("error", "warning", "success"):
        around = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        around.add_css_class(state)
        marks(around.append)
        box.append(around)

        def itself(widget, css_class=state):
            widget.add_css_class(css_class)
            box.append(widget)

        marks(itself)
    return box


def build():
    box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
    for side in ("top", "bottom", "start", "end"):
        getattr(box, f"set_margin_{side}")(18)
    rows = Gtk.ListBox()
    rows.add_css_class("boxed-list")
    rows.set_selection_mode(Gtk.SelectionMode.NONE)
    switch_row = Adw.SwitchRow(title="A switch that is on")
    switch_row.set_active(True)
    rows.append(switch_row)
    check_row = Adw.ActionRow(title="A check box")
    check = Gtk.CheckButton()
    check.set_active(True)
    check_row.add_prefix(check)
    rows.append(check_row)
    entry_row = Adw.EntryRow(title="A field")
    entry_row.set_text("Selected text in a field")
    rows.append(entry_row)
    box.append(rows)
    buttons = Gtk.Box(spacing=12)
    suggested = Gtk.Button(label="Default action")
    suggested.add_css_class("suggested-action")
    buttons.append(suggested)
    buttons.append(Gtk.Button(label="Other action"))
    pill = Gtk.Button(label="Accent")
    pill.add_css_class("pill")
    pill.add_css_class("suggested-action")
    buttons.append(pill)
    box.append(buttons)
    marks(box.append)
    notebook = Gtk.Notebook()
    for title in ("Tab one", "Tab two"):
        notebook.append_page(Gtk.Label(label=title), Gtk.Label(label=title))
    box.append(notebook)
    box.append(Gtk.LinkButton(uri="https://example.invalid/", label="A link"))
    accent = Gtk.Label(label="Accent text on the window")
    accent.add_css_class("accent")
    box.append(accent)
    return box, entry_row, accent


def main():
    app = Adw.Application(application_id="org.grassfield.AdwSpecimen")

    def activate(application):
        if os.environ.get("GF_SPECIMEN_SCHEME"):
            dark = os.environ["GF_SPECIMEN_SCHEME"] == "dark"
            application.get_style_manager().set_color_scheme(Adw.ColorScheme.FORCE_DARK if dark else Adw.ColorScheme.FORCE_LIGHT)
        window = Adw.ApplicationWindow(application=application, title=TITLE)
        window.set_default_size(560, 640)
        view = Adw.ToolbarView()
        view.add_top_bar(Adw.HeaderBar())
        content, entry_row, accent = build()
        view.set_content(own_colours() if os.environ.get("GF_SPECIMEN_OWN") else content)
        window.set_content(view)
        window.present()

        def ready():
            if not os.environ.get("GF_SPECIMEN_OWN"):
                entry_row.grab_focus()
                entry_row.select_region(0, 8)
                c = accent.get_color()
                print("ACCENT-TEXT #%02X%02X%02X" % tuple(round(min(max(v, 0), 1) * 255) for v in (c.red, c.green, c.blue)), flush=True)
                _, field = entry_row.compute_bounds(window)
                print("FIELD %d %d %d %d" % (field.get_x(), field.get_y(), field.get_width(), field.get_height()), flush=True)
            print("READY", flush=True)
            return False

        GLib.timeout_add(300, ready)
        if SECONDS > 0:
            GLib.timeout_add(int(SECONDS * 1000), application.quit)

    app.connect("activate", activate)
    app.run([])


main()
