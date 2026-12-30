#!/usr/bin/env python3
"""Gate A1's inventory (tests/visual/a11y-inventory.py) on a tree made here, without any bus: what counts as a control, what counts as a
name, and that a surface which did not open is never read as good. Then its list of surfaces (a11y-surfaces.txt) against the shell and
Settings: a new pane or popup is read, or said not to be. Run: python3 -I tests/visual/test_a11y_inventory.py
"""
import importlib.util
import os
import re
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
spec = importlib.util.spec_from_file_location("a11y_inventory", os.path.join(HERE, "a11y-inventory.py"))
inventory = importlib.util.module_from_spec(spec)
spec.loader.exec_module(inventory)


class Atspi:
    """The few names of gi.repository.Atspi the inventory reads."""

    class StateType:
        VISIBLE, FOCUSABLE, EDITABLE, READ_ONLY = range(4)

    class RelationType:
        LABELLED_BY = 1

    class CoordType:
        WINDOW = 1


class Node:
    def __init__(self, role, name="", children=(), actions=(), shown=True, editable=False, read_only=False, label=None, gone=False):
        self.role, self.name, self.children, self.actions, self.label, self.gone = role, name, list(children), list(actions), label, gone
        self.states = {Atspi.StateType.FOCUSABLE} | ({Atspi.StateType.VISIBLE} if shown else set())
        self.states |= ({Atspi.StateType.EDITABLE} if editable else set()) | ({Atspi.StateType.READ_ONLY} if read_only else set())

    def get_state_set(self):
        if self.gone:
            raise RuntimeError("the program took it away")
        return self

    def contains(self, state):
        return state in self.states

    def get_role_name(self):
        return self.role

    def get_name(self):
        return self.name

    def is_action(self):
        return bool(self.actions)

    def get_action_iface(self):
        return self

    def get_n_actions(self):
        return len(self.actions)

    def get_action_name(self, i):
        return self.actions[i]

    def get_relation_set(self):
        return [self] if self.label is not None else []

    def get_relation_type(self):
        return Atspi.RelationType.LABELLED_BY

    def get_n_targets(self):
        return 1

    def get_target(self, i):
        return Node("label", self.label)

    def get_child_count(self):
        return len(self.children)

    def get_child_at_index(self, i):
        return self.children[i]

    def get_component_iface(self):
        raise RuntimeError("no place here")


def read(*children, seen=None):
    return inventory.survey(Node("application", "grassfield", children), Atspi, seen=seen)


def unnamed(*children):
    return [inventory.told(c) for c in read(*children) if not inventory.named(c["name"], c["labels"])]


class Controls(unittest.TestCase):
    def test_a_button_without_a_name_is_found_where_it_is(self):
        found = unnamed(Node("frame", "Settings", [Node("panel", "Sound", [Node("button", "", actions=["Press"]), Node("button", "Test", actions=["Press"])])]))
        self.assertEqual(found, ['button in application "grassfield" > frame "Settings" > panel "Sound"'])

    def test_spaces_are_no_name_and_a_label_is_one(self):
        self.assertEqual(len(unnamed(Node("check box", "  "))), 1)
        self.assertEqual(unnamed(Node("slider", "", label="Volume")), [])
        self.assertEqual(len(unnamed(Node("slider", "", label=" "))), 1)

    def test_what_is_hidden_or_gone_is_left_out_and_what_it_holds_is_not_lost(self):
        self.assertEqual(read(Node("button", "", shown=False)), [])
        self.assertEqual(read(Node("button", "", gone=True)), [])
        self.assertEqual(len(unnamed(Node("filler", "", [Node("button", "")], shown=False))), 1)

    def test_texts_to_read_are_no_controls(self):
        # Qt says of every text that it can take the focus.
        self.assertEqual(read(Node("label", ""), Node("heading", "Sound"), Node("image", "")), [])
        # A document one can only select and copy says EDITABLE and READ_ONLY; a field says EDITABLE alone.
        self.assertEqual(read(Node("text", "", editable=True, read_only=True), Node("text", "")), [])
        self.assertEqual(len(unnamed(Node("text", "", editable=True))), 1)

    def test_a_row_that_holds_its_control_is_none_itself(self):
        row = Node("panel", "", [Node("button", "Keyboard Shortcuts…", actions=["Press"])], actions=["Press"])
        self.assertEqual([c["name"] for c in read(row)], ["Keyboard Shortcuts…"])
        # Alone, what can be pressed is a control, whatever it calls itself.
        self.assertEqual(len(unnamed(Node("panel", "", [Node("label", "Open")], actions=["Press"]))), 1)
        self.assertEqual(len(unnamed(Node("unknown", "", actions=["Set Focus"]))), 1)

    def test_what_stays_behind_a_surface_is_read_once(self):
        bar = [Node("button", "Search"), Node("button", "")]
        rest = {inventory.key(c) for c in read(*bar)}
        opened = read(*bar, Node("dialog", "Help", [Node("button", "")]))
        self.assertEqual([c["around"] for c in inventory.beyond(opened, rest)], [['application "grassfield"', 'dialog "Help"']])

    def test_every_node_shown_is_seen_for_expect(self):
        seen = []
        read(Node("dialog", "Help", [Node("label", "Topics")]), Node("frame", "Hidden", shown=False), seen=seen)
        self.assertEqual(seen, ['application "grassfield"', 'dialog "Help"', 'label "Topics"'])

    def test_the_record(self):
        said = inventory.summary("Help", read(Node("button", "Close"), Node("button", "")))
        self.assertEqual((said["surface"], said["controls"], len(said["unnamed"])), ("Help", 2, 1))


def rows():
    out = []
    with open(os.path.join(HERE, "a11y-surfaces.txt"), encoding="utf-8") as f:
        for line in f:
            if line.strip() and not line.startswith("#"):
                out.append([field.strip() for field in line.rstrip("\n").split("|")])
    return out


def source(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


class Surfaces(unittest.TestCase):
    def test_each_row_says_how_to_open_it_and_what_must_be_there(self):
        for row in rows():
            if row[0] == "unread":
                continue
            with self.subTest(row=row):
                expect = {"shell": 4, "settings": 3, "app": 3}[row[0]]
                self.assertIn(len(row), (expect + 1, expect + 2))
                self.assertTrue(row[1] and row[expect])
                re.compile(row[expect])

    def test_every_pane_of_settings_is_read(self):
        panes = set(re.findall(r'\{id: "([a-z-]+)",[^\n]*?title: qsTranslate\("Main"', source("ui", "Grassfield", "Ui", "SearchIndex.js")))
        self.assertGreater(len(panes), 40)
        self.assertEqual({row[2] for row in rows() if row[0] == "settings"}, panes)

    def test_every_popup_is_read_or_said_not_to_be(self):
        text = source("shell", "services", "PopupKinds.js")
        kinds = set(re.findall(r'"(\w+)"', re.search(r"const kinds = \[(.*?)\];", text, re.S).group(1)))
        read_kinds = {row[2].split()[2] for row in rows() if row[0] == "shell" and row[2].startswith("menubar ")} | {"emoji", "dock", "wirelessDisplay"}
        unread = {kind for row in rows() if row[0] == "unread" for kind in row[1].split()}
        self.assertEqual(read_kinds & unread, set())
        self.assertEqual(read_kinds | unread, kinds)


if __name__ == "__main__":
    unittest.main()
