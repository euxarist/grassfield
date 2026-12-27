#!/usr/bin/env python3
"""A stand-in for grassfield-menu-bridge (menu/1, docs/specs/menu-bridge.md) that writes every line it is sent, for tests/shell/search_menu.sh.

bridge.py SOCKET LOG. Two windows have menus: 1a, an editor whose menus are full, and 2b, an application that fills a menu when it opens (Electron): its titles
come with nothing under them, and hold their commands once asked. Choosing "Rename Tab" makes the editor give its menus again without "Close Tab"."""
import json
import os
import socket
import sys

path, log_path = sys.argv[1:3]


def item(number, label, **extra):
    return {"id": number, "type": "standard", "label": label, "enabled": True, "visible": True, **extra}


def menu(number, label, children, **extra):
    return item(number, label, submenu=True, children=children, **extra)


def editor(number, tabs):
    """The numbers start at `number`: an application can number its commands again."""
    return [
        menu(number, "File", [item(number + 1, "New Snail"), menu(number + 2, "Open Recent", [item(number + 3, "secret divorce letter.odt")]), item(number + 4, "Send Snail", enabled=False)]),
        menu(number + 5, "Edit", [item(number + 6, "Find Snail…", shortcut=[["Control", "Shift", "F"]]), item(number + 7, "Snail Mode", **{"toggle-type": "checkmark", "toggle-state": 1}), item(number + 8, "Lock the Snails")]),
        menu(number + 10, "Tabs", [item(number + 11 + i, label) for i, label in enumerate(tabs)] + [menu(number + 20, "Move Snail Tab", [])]),
    ]


def electron(filled):
    return [menu(1, "Garden", [item(2, "Water the Snails")] if filled else []), menu(3, "Empty", [])]


server = socket.socket(socket.AF_UNIX)
server.bind(path)
server.listen(4)
log = open(log_path, "a", encoding="utf-8", buffering=1)
print("ready", flush=True)
while True:
    conn, _ = server.accept()
    revision = 0
    items = {"1a": editor(1, ["Rename Tab", "Close Tab"]), "2b": electron(False)}

    def send(message):
        conn.sendall((json.dumps(message) + "\n").encode())

    def show(window):
        global revision
        revision += 1
        send({"type": "menu", "window": window, "revision": revision, "items": items[window]})

    for line in conn.makefile(encoding="utf-8"):
        log.write(line)
        message = json.loads(line)
        kind, window = message["type"], message.get("window", "")
        if kind == "hello":
            send({"type": "status", "v": "menu/1", "state": "ready", "registrar": True})
        elif kind == "open" and window in items:
            show(window)
        elif kind == "about-to-show" and window == "2b" and message["id"] == 1:
            items[window] = electron(True)
            show(window)
        elif kind == "activate" and window == "1a" and message["id"] == 12:
            items[window] = editor(101, ["Rename Tab"])
            show(window)
