"""A stand-in for UPower on a test's own system bus (DBUS_SYSTEM_BUS_ADDRESS): a laptop whose power source is the file given, "1" on battery.

Used by tests/shell/document_index.sh. Never the machine's bus: the address must be given.
"""
import os
import sys
from gi.repository import Gio, GLib
P = "org.freedesktop.UPower"
XML = """<node><interface name="org.freedesktop.UPower"><method name="EnumerateDevices"><arg type="ao" direction="out"/></method>
<method name="GetDisplayDevice"><arg type="o" direction="out"/></method><method name="GetCriticalAction"><arg type="s" direction="out"/></method>
<signal name="DeviceAdded"><arg type="o"/></signal><property name="DaemonVersion" type="s" access="read"/><property name="OnBattery" type="b" access="read"/>
<property name="LidIsClosed" type="b" access="read"/><property name="LidIsPresent" type="b" access="read"/></interface>
<interface name="org.freedesktop.UPower.Device"><property name="Type" type="u" access="read"/><property name="WarningLevel" type="u" access="read"/><property name="Percentage" type="d" access="read"/>
<property name="State" type="u" access="read"/><property name="IsPresent" type="b" access="read"/><property name="PowerSupply" type="b" access="read"/></interface></node>"""
info = Gio.DBusNodeInfo.new_for_xml(XML)
state = {"b": open(sys.argv[1]).read().strip() == "1"}
def call(c, s, path, i, m, a, inv):
    inv.return_value({"EnumerateDevices": GLib.Variant("(ao)", (["/org/freedesktop/UPower/devices/DisplayDevice"],)), "GetDisplayDevice": GLib.Variant("(o)", ("/org/freedesktop/UPower/devices/DisplayDevice",)),
                      "GetCriticalAction": GLib.Variant("(s)", ("PowerOff",))}[m])
def get(c, s, path, i, p):
    return {"DaemonVersion": GLib.Variant("s", "1.91.6"), "OnBattery": GLib.Variant("b", state["b"]), "LidIsClosed": GLib.Variant("b", False), "LidIsPresent": GLib.Variant("b", True),
            "Type": GLib.Variant("u", 2), "WarningLevel": GLib.Variant("u", 1), "Percentage": GLib.Variant("d", 70.0), "State": GLib.Variant("u", 2 if state["b"] else 1),
            "IsPresent": GLib.Variant("b", True), "PowerSupply": GLib.Variant("b", True)}[p]
if not os.environ.get("DBUS_SYSTEM_BUS_ADDRESS"):
    sys.exit("DBUS_SYSTEM_BUS_ADDRESS is not set")
bus = Gio.bus_get_sync(Gio.BusType.SYSTEM)
bus.register_object("/org/freedesktop/UPower", info.interfaces[0], call, get, None)
bus.register_object("/org/freedesktop/UPower/devices/DisplayDevice", info.interfaces[1], call, get, None)
def tick():
    b = open(sys.argv[1]).read().strip() == "1"
    if b != state["b"]:
        state["b"] = b
        bus.emit_signal(None, "/org/freedesktop/UPower", "org.freedesktop.DBus.Properties", "PropertiesChanged", GLib.Variant("(sa{sv}as)", (P, {"OnBattery": GLib.Variant("b", b)}, [])))
    return True
GLib.timeout_add(200, tick)
Gio.bus_own_name_on_connection(bus, P, 0, None, None)
GLib.MainLoop().run()
