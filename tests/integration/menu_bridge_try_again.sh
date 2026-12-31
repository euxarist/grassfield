#!/usr/bin/env bash
# The notice of a menu bridge that gave up, from the notice to its button (stability audit 2026-12-30, ST-B04). A bridge killed five
# times gives up and says so with Try Again. The notification server answers with the notice's number four seconds late, as a busy
# shell does: seen on the bench, the bridge had stopped waiting after two, and the button did nothing.
#   1. the bridge gives up, and one notice with the button is asked for
#   2. a click on the button of another notice changes nothing
#   3. a click on its own: the crashes are forgotten and menus are served again
# Needs no compositor: a private dbus-daemon and a stand-in notification server (gi).
# Usage: tests/integration/menu_bridge_try_again.sh      Exit: 0 PASS, 1 FAIL, 2 environment error.
set -uo pipefail

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
bridge=$root/.dev/build/grassfield-menu-bridge
fail=0
check() { # <description> <command...>
  local what=$1
  shift
  if "$@"; then printf '  PASS %s\n' "$what"; else printf '  FAIL %s\n' "$what"; fail=1; fi
}
die() { printf 'ENVIRONMENT: %s\n' "$*"; exit 2; }
wait_until() { # <seconds> <command...>
  local limit=$(($1 * 10)) i
  shift
  for ((i = 0; i < limit; i++)); do
    "$@" && return 0
    sleep 0.1
  done
  return 1
}

command -v dbus-daemon >/dev/null || die "dbus-daemon is needed"
python3 -c 'import gi' 2>/dev/null || die "python3 with gi is needed"
[[ -x $bridge ]] || "$root/bridges/menu-bridge/build-direct.sh" >/dev/null || die "bridge build failed"
work=$(mktemp -d "${TMPDIR:-/tmp}/gf-mt.XXXXXX") || die "no temp dir"
chmod 700 "$work"
pids=()
trap 'kill "${pids[@]}" 2>/dev/null; rm -rf "$work"' EXIT
log=$work/bridge.log
sock=$work/bridge.sock

setsid dbus-daemon --session --nofork --print-address=1 >"$work/bus" 2>/dev/null </dev/null &
pids+=($!)
wait_until 5 test -s "$work/bus" || die "no private bus"
export DBUS_SESSION_BUS_ADDRESS
DBUS_SESSION_BUS_ADDRESS=$(head -n 1 "$work/bus")

mkfifo "$work/clicks"
cat >"$work/server.py" <<'PY'
import os
import sys
import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib
XML = """<node><interface name="org.freedesktop.Notifications"><method name="Notify"><arg type="s" direction="in"/><arg type="u" direction="in"/>
<arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="as" direction="in"/>
<arg type="a{sv}" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="out"/></method></interface></node>"""
NAME, PATH = "org.freedesktop.Notifications", "/org/freedesktop/Notifications"
bus = Gio.bus_get_sync(Gio.BusType.SESSION)

def answer(invocation):
    invocation.return_value(GLib.Variant("(u)", (7,)))
    print("answered", flush=True)
    return False

def called(_bus, _sender, _path, _interface, _method, arguments, invocation):
    print("notify", arguments.unpack()[5], flush=True)
    GLib.timeout_add(4000, answer, invocation)

def click(channel, _condition):
    line = os.read(channel, 64).decode()
    if line.strip():
        bus.emit_signal(None, PATH, NAME, "ActionInvoked", GLib.Variant("(us)", (int(line), "try-again")))
        print("clicked", line.strip(), flush=True)
    return True

bus.register_object(PATH, Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], called, None, None)
Gio.bus_own_name_on_connection(bus, NAME, 0, lambda *_: print("ready", flush=True), None)
clicks = os.open(sys.argv[1], os.O_RDWR)
GLib.io_add_watch(clicks, GLib.IO_IN, click)
GLib.MainLoop().run()
PY
python3 -I "$work/server.py" "$work/clicks" >"$work/server.log" 2>&1 &
pids+=($!)
wait_until 10 grep -q '^ready' "$work/server.log" || die "the notification server did not start: $(<"$work/server.log")"

ready() { [[ $(grep -c 'menu/1 on' "$log") -ge $1 ]]; }
start() { # <how many starts the log then holds>
  env -u GRASSFIELD_SESSION GRASSFIELD_DEV=1 GRASSFIELD_MENU_BRIDGE_SOCKET="$sock" "$bridge" >>"$log" 2>&1 </dev/null &
  pid=$!
  pids+=("$pid")
  wait_until 10 ready "$1" || die "the bridge did not start: $(<"$log")"
}
for n in 1 2 3 4 5; do
  start "$n"
  kill -KILL "$pid"
  wait "$pid" 2>/dev/null
done
start 6

check "1. killed five times, the bridge gives up" grep -q 'gave up: 5 crashes' "$log"
check "1. one notice, with the button" wait_until 10 grep -q "^notify \['try-again'" "$work/server.log"
wait_until 10 grep -q '^answered' "$work/server.log" || die "the server did not answer"
sleep 0.5
echo 8 >"$work/clicks"
wait_until 5 grep -q '^clicked 8' "$work/server.log"
sleep 1
check "2. a click on another notice changes nothing" bash -c '! grep -q "menus are served again" "$1"' _ "$log"
echo 7 >"$work/clicks"
check "3. Try Again, answered late: menus are served again" wait_until 5 grep -q 'asked to try again: the crashes are forgotten' "$log"
check "said once" test "$(grep -c '^notify' "$work/server.log")" = 1
check "the bridge is alive" kill -0 "$pid"
((fail == 0)) || { cat "$log" "$work/server.log"; }
exit "$fail"
