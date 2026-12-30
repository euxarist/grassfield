#!/usr/bin/python3 -I
"""portal.py STAND-IN: the two ends of a screen share on a private session bus, for tests/shell/share_picker_leave.sh.

The portal's side, org.freedesktop.portal.Desktop: SelectSources from any program goes on to the other side with a session's path made from
the caller's unique name, as xdg-desktop-portal makes it (`:1.73` -> .../session/1_73/<token>), and is answered when that one is.
xdph's side, org.freedesktop.impl.portal.desktop.hyprland, on a connection of its own: its SelectSources runs STAND-IN, one at a time, as xdph
runs its picker, and answers with what it printed. Forge(s) sends the second side a request that did not come through the portal, with the
session's path of the unique name given. The text of SelectSources is how long the app would keep its choice ("1" until it quits, "2" for good).
Again() is xdph that restarts: another connection has its name, and what waited at the first one is never answered."""
import collections
import subprocess
import sys

import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib

PATH = "/org/freedesktop/portal/desktop"
IMPL = "org.freedesktop.impl.portal.ScreenCast"
BACK = "org.freedesktop.impl.portal.desktop.hyprland"
FRONT_XML = """<node><interface name="org.freedesktop.portal.ScreenCast"><method name="SelectSources"><arg type="s" direction="in"/><arg type="s" direction="out"/></method></interface>
<interface name="site.grassfield.Test"><method name="Forge"><arg type="s" direction="in"/><arg type="s" direction="out"/></method>
<method name="Again"/></interface></node>"""
BACK_XML = """<node><interface name="%s"><method name="SelectSources"><arg type="o" direction="in"/><arg type="o" direction="in"/><arg type="s" direction="in"/>
<arg type="a{sv}" direction="in"/><arg type="u" direction="out"/><arg type="a{sv}" direction="out"/></method></interface></node>""" % IMPL


def connection():
    flags = Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION
    return Gio.DBusConnection.new_for_address_sync(Gio.dbus_address_get_for_bus_sync(Gio.BusType.SESSION, None), flags, None, None)


front, back, stranger = connection(), connection(), connection()
count = 0


def asked(conn, sender, path, interface, method, params, call):
    global count
    if method == "Again":
        again()
        call.return_value(None)
        return
    count += 1
    who = params.unpack()[0]
    session = "%s/session/%s/%s%d" % (PATH, (sender if method == "SelectSources" else who)[1:].replace(".", "_"), "gf", count)
    options = {"types": GLib.Variant("u", 1)}
    if method == "SelectSources" and who.isdigit():
        options["persist_mode"] = GLib.Variant("u", int(who))
    args = GLib.Variant("(oosa{sv})", ("%s/request/1_1/gf%d" % (PATH, count), session, "", options))

    def answered(source, result):
        try:
            code, results = source.call_finish(result).unpack()
            call.return_value(GLib.Variant("(s)", (results.get("selection", "refused %d" % code),)))
        except GLib.Error as e:
            call.return_value(GLib.Variant("(s)", ("error " + e.message,)))

    (front if method == "SelectSources" else stranger).call(BACK, PATH, IMPL, "SelectSources", args, None, Gio.DBusCallFlags.NONE, 60000, None, answered)


waiting = collections.deque()
running = False


def next_picker():
    global running
    if running or not waiting:
        return
    running = True
    call, mine = waiting.popleft(), back
    picker = Gio.Subprocess.new([sys.argv[1]], Gio.SubprocessFlags.STDOUT_PIPE)

    def done(source, result):
        global running
        out = source.communicate_utf8_finish(result)[1].strip()
        if mine is not back:
            return
        call.return_value(GLib.Variant("(ua{sv})", (0 if out else 1, {"selection": GLib.Variant("s", out)} if out else {})))
        running = False
        next_picker()

    picker.communicate_utf8_async(None, None, done)


def pick(conn, sender, path, interface, method, params, call):
    waiting.append(call)
    next_picker()


def serve():
    back.register_object(PATH, Gio.DBusNodeInfo.new_for_xml(BACK_XML).interfaces[0], pick, None, None)
    return Gio.bus_own_name_on_connection(back, BACK, Gio.BusNameOwnerFlags.NONE, None, None)


def again():
    global back, name, running
    Gio.bus_unown_name(name)
    waiting.clear()
    back, running = connection(), False
    name = serve()


for info in Gio.DBusNodeInfo.new_for_xml(FRONT_XML).interfaces:
    front.register_object(PATH, info, asked, None, None)
name = serve()
Gio.bus_own_name_on_connection(front, "org.freedesktop.portal.Desktop", Gio.BusNameOwnerFlags.NONE, lambda *a: print("ready", flush=True), None)
GLib.MainLoop().run()
