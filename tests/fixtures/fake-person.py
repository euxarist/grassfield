#!/usr/bin/env python3
"""What the system knows of the person, for tests/integration/passkeys.sh: a pretend polkit and a pretend logind on a private "system" bus.

  fake-person.py --log FILE --state FILE

org.freedesktop.PolicyKit1.Authority: CheckAuthorization answers as polkitd 128 does for an action that asks (auth_self): "a challenge"
when the caller does not let it ask, else what the state says, once; CancelCheckAuthorization ends a question that waits with polkitd's
own error. org.freedesktop.login1.Session at /org/freedesktop/login1/session/auto: Active and LockedHint.

The state is a JSON file read at each call: {"proof": "yes" | "no" | "wait" | "granted", "active": true, "locked": false}; "granted": a rule that
lets the action through without asking. Every call is one JSON line in --log. Refuses any bus that is not under GF_TEST_BUS_DIR
(the rule of the tests' fakes). Run it with python3 -I.
"""
import argparse
import json
import os
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

XML = """<node>
<interface name="org.freedesktop.PolicyKit1.Authority">
  <method name="CheckAuthorization">
    <arg type="(sa{sv})" direction="in"/><arg type="s" direction="in"/><arg type="a{ss}" direction="in"/><arg type="u" direction="in"/><arg type="s" direction="in"/>
    <arg type="(bba{ss})" direction="out"/>
  </method>
  <method name="CancelCheckAuthorization"><arg type="s" direction="in"/></method>
</interface>
<interface name="org.freedesktop.login1.Session">
  <property name="Active" type="b" access="read"/>
  <property name="LockedHint" type="b" access="read"/>
</interface>
</node>"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--log", required=True)
    ap.add_argument("--state", required=True)
    args = ap.parse_args()
    address = os.environ.get("DBUS_SYSTEM_BUS_ADDRESS", "")
    root = os.environ.get("GF_TEST_BUS_DIR", "")
    if not root or not address.startswith("unix:path=" + root + "/"):
        sys.exit("fake-person: refused: not a private test bus under GF_TEST_BUS_DIR")

    waiting = {}

    def log(**line):
        with open(args.log, "a", encoding="utf-8") as f:
            f.write(json.dumps(line) + "\n")

    def state():
        with open(args.state, encoding="utf-8") as f:
            return json.load(f)

    def answer(invocation, authorized, challenge):
        invocation.return_value(GLib.Variant("((bba{ss}))", ((authorized, challenge, {}),)))

    def call(_bus, sender, _path, _interface, method, params, invocation):
        if method == "CancelCheckAuthorization":
            (cancellation,) = params.unpack()
            log(cancel=cancellation)
            invocation.return_value(None)
            if cancellation in waiting:
                waiting.pop(cancellation).return_dbus_error("org.freedesktop.PolicyKit1.Error.Cancelled", "cancelled")
            return
        (kind, details), action, extra, flags, cancellation = params.unpack()
        log(action=action, subject=kind, self=details.get("name") == sender, details=extra, flags=flags, cancellation=cancellation)
        proof = state()["proof"]
        if proof == "granted":
            answer(invocation, True, False)
        elif not flags & 1:
            answer(invocation, False, True)
        elif proof == "wait":
            waiting[cancellation] = invocation
        else:
            answer(invocation, proof == "yes", False)

    def get(_bus, _sender, _path, _interface, name):
        return GLib.Variant("b", state()["active" if name == "Active" else "locked"])

    bus = Gio.DBusConnection.new_for_address_sync(
        address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
    node = Gio.DBusNodeInfo.new_for_xml(XML)
    bus.register_object("/org/freedesktop/PolicyKit1/Authority", node.lookup_interface("org.freedesktop.PolicyKit1.Authority"), call, None, None)
    bus.register_object("/org/freedesktop/login1/session/auto", node.lookup_interface("org.freedesktop.login1.Session"), call, get, None)
    loop = GLib.MainLoop()
    bus.connect("closed", lambda *_: loop.quit())
    for name in ("org.freedesktop.PolicyKit1", "org.freedesktop.login1"):
        Gio.bus_own_name_on_connection(bus, name, Gio.BusNameOwnerFlags.DO_NOT_QUEUE, lambda _b, n: log(owned=n), lambda *_: loop.quit())
    loop.run()


if __name__ == "__main__":
    main()
