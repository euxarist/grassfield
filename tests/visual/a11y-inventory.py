#!/usr/bin/env python3
"""Lists the controls of one program that a screen reader would announce without a name (gate A1, cahier R-8.2; docs/testing/gates.md).

It reads the accessibility tree (AT-SPI) that a program of the nested session exposes, over the same private bus and with the same guards
as a11y-find.py: never the owner's. tests/visual/a11y-inventory.sh opens the shell's surfaces and the applications one after the other and
runs this on each.

  a11y-inventory.py (--pid PID | --program NAME) --surface NAME [--expect REGEX] [--rest FILE | --beyond FILE] [--out FILE] [--wait SECONDS] [--all]

--program: every program of that bus whose file has this name (an application started through a wrapper).
A control is what is shown and can be focused, pressed or changed, what a scroll view holds out of sight included: a node with a control's
role, a field one can write in, or what has a press, toggle or value action. Windows, texts to read, and panes that hold controls are none.
Its name is its accessible name, or that of the node that labels it.
Prints "NAME: N controls, U without a name" and one line for each of those (role, place, the named things around it); --all prints every
control, --out adds one JSON line to FILE. --expect: the surface is read once the `role "name"` of a node shown matches; it may then hold no
control. --rest keeps in FILE what the program shows when nothing is open; --beyond reads it back and leaves those controls out.
Exit 0: every control has a name; 1: some have none; 2: a usage or bus error, or not read within --wait seconds (10): the program exposes
nothing, what --expect asks for is not there, or no control without it. An empty tree proves nothing.
"""
import argparse
import importlib.util
import json
import os
import re
import sys
import time
import warnings

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("a11y_find", os.path.join(HERE, "a11y-find.py"))
a11y_find = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(a11y_find)

# AT-SPI role names, at-spi2-core 2.60 and before it ("button" was "push button", "entry" was "text").
CONTROLS = {"button", "push button", "toggle button", "push button menu", "check box", "check menu item", "radio button", "radio menu item", "switch",
            "slider", "spin button", "combo box", "entry", "password text", "link", "menu item", "list item", "tree item", "page tab", "icon",
            "dial", "color chooser", "table cell", "date editor", "hotkey field"}
# What holds controls: focusable at times (a window, a list), named by what is in it.
HOLDERS = {"application", "frame", "window", "dialog", "alert", "panel", "filler", "layered pane", "scroll pane", "viewport", "split pane", "list", "list box",
           "tree", "tree table", "table", "menu", "menu bar", "popup menu", "tool bar", "page tab list", "scroll bar", "separator", "grouping", "section", "form",
           "document frame", "document web", "document text", "status bar", "tool tip", "notification", "canvas", "redundant object"}
# Texts and pictures to read. Qt says of every one that it can take the focus: only an action makes a control of them.
READ = {"label", "heading", "static", "text caption", "caption", "paragraph", "image", "level bar", "progress bar"}
ACTIONS = {"press", "toggle", "increase", "decrease", "showmenu"}


def is_control(said, inside=0):
    """Whether a node is a control. `inside`: how many controls it holds."""
    role = said["role"]
    if role == "text":  # a field, or a text one can only select and copy
        return said["editable"]
    if role in CONTROLS:
        return True
    if role in HOLDERS or role in READ:
        # A row of a form says it can be pressed when what it holds can: alone, it is a control of its own.
        return inside == 0 and any(a.lower() in ACTIONS for a in said["actions"])
    return said["focusable"] or any(a.lower() in ACTIONS for a in said["actions"])


def named(name, labels):
    return any(text and text.strip() for text in [name, *labels])


def read(node, Atspi):
    """One node as plain values, None when the program took it away meanwhile."""
    try:
        states = node.get_state_set()
        # Qt says VISIBLE of what a scroll view holds out of sight, and SHOWING only of what is in the window.
        shown = states.contains(Atspi.StateType.VISIBLE)
        focusable = states.contains(Atspi.StateType.FOCUSABLE)
        editable = states.contains(Atspi.StateType.EDITABLE) and not states.contains(Atspi.StateType.READ_ONLY)
        role = node.get_role_name() or ""
        name = node.get_name() or ""
        actions = []
        if node.is_action():
            iface = node.get_action_iface()
            actions = [iface.get_action_name(i) or "" for i in range(iface.get_n_actions())]
        labels = []
        if not name.strip():
            for relation in node.get_relation_set() or []:
                if relation.get_relation_type() == Atspi.RelationType.LABELLED_BY:
                    labels += [relation.get_target(i).get_name() or "" for i in range(relation.get_n_targets())]
        return {"role": role, "name": name, "labels": labels, "shown": shown, "focusable": focusable, "editable": editable, "actions": actions}
    except Exception:
        return None


def place(node, Atspi):
    try:
        box = node.get_component_iface().get_extents(Atspi.CoordType.WINDOW)
        return [box.x, box.y, box.width, box.height]
    except Exception:
        return None


def around(path):
    """The named things a control is in, outermost first: enough to find it in the code."""
    return [f'{role} "{name.strip()}"' for role, name in path if name.strip()][-3:]


def survey(node, Atspi, path=(), seen=None):
    """The controls shown in `node`, itself first: their plain values, with where they are. `seen` gets the `role "name"` of every node shown."""
    if node is None or len(path) > 64:
        return []
    said = read(node, Atspi)
    if said is None:
        return []
    if said["shown"] and seen is not None:
        seen.append(f'{said["role"]} "{said["name"].strip()}"')
    inside = []
    try:
        count = node.get_child_count()
    except Exception:
        count = 0
    for i in range(count):
        try:
            child = node.get_child_at_index(i)
        except Exception:
            continue
        inside += survey(child, Atspi, (*path, (said["role"], said["name"])), seen)
    if said["shown"] and is_control(said, len(inside)):
        return [dict(said, place=place(node, Atspi), around=around(path)), *inside]
    return inside


def key(control):
    # Not its place: an item more in the menu bar moves the others.
    return json.dumps([control["role"], control["name"], control["around"]], ensure_ascii=False)


def beyond(controls, rest):
    """The controls that are not among those of `rest` (keys)."""
    return [c for c in controls if key(c) not in rest]


def summary(surface, controls):
    unnamed = [c for c in controls if not named(c["name"], c["labels"])]
    return {"surface": surface, "controls": len(controls), "unnamed": [{k: c[k] for k in ("role", "place", "around", "actions")} for c in unnamed]}


def wanted(pid, args):
    if args.pid:
        return pid == args.pid
    try:
        return os.path.basename(os.readlink(f"/proc/{pid}/exe")) == args.program
    except OSError:
        return False


def told(control):
    x = control["place"]
    where = f" at {x[0]},{x[1]}, {x[2]}x{x[3]}" if x else ""
    return f'{control["role"] or "no role"}{where}' + (" in " + " > ".join(control["around"]) if control["around"] else "")


def main():
    parser = argparse.ArgumentParser()
    which = parser.add_mutually_exclusive_group(required=True)
    which.add_argument("--pid", type=int)
    which.add_argument("--program")
    parser.add_argument("--surface", required=True)
    parser.add_argument("--out")
    parser.add_argument("--expect")
    parser.add_argument("--rest")
    parser.add_argument("--beyond")
    parser.add_argument("--wait", type=float, default=10)
    parser.add_argument("--all", action="store_true")
    args = parser.parse_args()
    a11y_find.private_bus_or_exit()
    import gi
    gi.require_version("Atspi", "2.0")
    a11y_find.accessibility_bus_or_exit()
    from gi.repository import Atspi
    rest = set()
    if args.beyond:
        with open(args.beyond, encoding="utf-8") as f:
            rest = set(json.load(f))
    deadline = time.monotonic() + args.wait
    while True:
        controls, seen = [], []
        desktop = Atspi.get_desktop(0)
        for i in range(desktop.get_child_count()):
            app = desktop.get_child_at_index(i)
            try:
                if app is None or not wanted(app.get_process_id(), args):
                    continue
            except Exception:
                continue
            controls += beyond(survey(app, Atspi, seen=seen), rest)
        opened = not args.expect or any(re.search(args.expect, text) for text in seen)
        if (controls and opened) or time.monotonic() >= deadline:
            break
        time.sleep(0.25)
    if not seen or not opened or not (controls or args.expect):
        print(f"{args.surface}: not read: " + (("it holds no control" if opened else "it did not open") if seen else f"{args.program or args.pid} exposes nothing"))
        return 2
    if args.rest:
        with open(args.rest, "w", encoding="utf-8") as f:
            json.dump(sorted({key(c) for c in controls}), f, ensure_ascii=False)
    result = summary(args.surface, controls)
    print(f'{args.surface}: {result["controls"]} controls, {len(result["unnamed"])} without a name')
    if args.all:
        for control in controls:
            print(f'   "{control["name"].strip()}": {told(control)}')
    for control in result["unnamed"]:
        print(f"   no name: {told(control)}")
    if args.out:
        with open(args.out, "a", encoding="utf-8") as out:
            out.write(json.dumps(result, ensure_ascii=False) + "\n")
    return 1 if result["unnamed"] else 0


if __name__ == "__main__":
    warnings.filterwarnings("ignore")
    sys.exit(main())
