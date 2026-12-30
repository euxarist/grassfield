#!/usr/bin/env bash
# grassfield-passkeys as a browser meets it (ADR-0117; docs/specs/passkeys.md, "Tests"): python-fido2, which is no code of ours, speaks CTAP2 to the
# real program, makes passkeys and checks their signatures as a site does (tests/integration/passkeys.d/browser.py). The program's own Vault calls,
# polkit calls, window and commands run; what is pretend is the other side of each: the broker's socket (there is no /dev/uhid here), the
# Secret Service, polkit with logind, and the person, who is a file.
#
# No real bus, Vault, unit or device is touched: a development process with buses and directories of the test's own (ADR-0019). SKIP without
# python-fido2. The real chain (uhid, udev, Chromium, Firefox) is docs/testing/passkeys.md.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
name=passkeys
for tool in dbus-daemon jq python3; do
  command -v "$tool" >/dev/null || { echo "SKIP $name: $tool is not installed"; exit 0; }
done
python3 -I -c 'import gi; gi.require_version("Gio", "2.0")' 2>/dev/null || { echo "SKIP $name: python-gobject is not installed"; exit 0; }
python3 -I -c 'import fido2.ctap2, fido2.server' 2>/dev/null || { echo "SKIP $name: python-fido2 is not installed"; exit 0; }
bin=${GRASSFIELD_PASSKEYS_BIN:-$root/.dev/build/grassfield-passkeys}
window=$(dirname "$bin")/grassfield-passkeys-window
if [[ -z ${GRASSFIELD_PASSKEYS_BIN:-} ]]; then
  "$root/apps/passkeys/build-direct.sh" >/dev/null || { echo "FAIL $name: the program does not build"; exit 1; }
fi

tmp=$(mktemp -d)
pids=()
cleanup() {
  local p
  for p in "${pids[@]}"; do kill "$p" 2>/dev/null; done
  wait 2>/dev/null
  rm -rf "$tmp"
}
trap cleanup EXIT
until_ok() { # <command...>: succeeds within 8 s
  local i
  for ((i = 0; i < 80; i++)); do "$@" >/dev/null 2>&1 && return 0; sleep 0.1; done
  return 1
}

export HOME=$tmp/home XDG_CONFIG_HOME=$tmp/config XDG_DATA_HOME=$tmp/data XDG_STATE_HOME=$tmp/state XDG_CACHE_HOME=$tmp/cache XDG_RUNTIME_DIR=$tmp/run
export LANG=C.UTF-8 LC_ALL=C.UTF-8 GRASSFIELD_DEV=1 GF_TEST_BUS=1 GF_TEST_BUS_DIR=$tmp
unset GRASSFIELD_SESSION DISPLAY WAYLAND_DISPLAY NOTIFY_SOCKET
mkdir -p "$HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
for bus in session system; do
  sed "s|@BUS@|$tmp/$bus|" >"$tmp/$bus.conf" <<'Y'
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:path=@BUS@</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>
Y
  dbus-daemon --config-file="$tmp/$bus.conf" --nofork >"$tmp/$bus.log" 2>&1 &
  pids+=($!)
  until_ok test -S "$tmp/$bus" || { echo "SKIP $name: no private bus here"; exit 0; }
done
export DBUS_SESSION_BUS_ADDRESS=unix:path=$tmp/session DBUS_SYSTEM_BUS_ADDRESS=unix:path=$tmp/system

# A window that answers what the file says, and one that waits until it is told to go.
cat >"$tmp/window" <<'Y'
#!/usr/bin/env bash
question=$(cat)
printf '%s\n' "$question" >>"$GF_TEST_BUS_DIR/questions"
answer=$(cat "$GF_TEST_BUS_DIR/answer")
if [[ $answer == wait ]]; then
  echo "$$" >"$GF_TEST_BUS_DIR/window.pid"
  exec sleep 60
fi
[[ $answer == no ]] && exit 1
printf '%s\n' "$answer"
Y
chmod +x "$tmp/window"
# The two things systemd knows of a unit, apart. "slow": the change is made, and the call outlasts the wait, as a reload does; "stuck": the unit does not
# come up in time; "broken": nothing is changed; "mute": no answer at all.
cat >"$tmp/systemctl" <<'Y'
#!/usr/bin/env bash
d=$GF_TEST_BUS_DIR
is() { [[ " $(cat "$d/systemd" 2>/dev/null) " == *" $1 "* ]]; }
printf '%s\n' "$*" >>"$d/systemctl.log"
is mute && exec sleep 30
case $2 in
  enable | disable)
    is broken && exit 1
    [[ $2 == enable ]] && echo enabled >"$d/unit.file" || echo disabled >"$d/unit.file"
    # As the real one does with --now, where the wait has not ended before.
    is slow && exec sleep 30
    [[ $* == *--now* ]] && { [[ $2 == enable ]] && echo active >"$d/unit.active" || echo inactive >"$d/unit.active"; } ;;
  start) is stuck && exec sleep 30; echo active >"$d/unit.active" ;;
  stop) echo inactive >"$d/unit.active" ;;
  show) printf 'UnitFileState=%s\nActiveState=%s\nStatusText=%s\n' "$(cat "$d/unit.file")" "$(cat "$d/unit.active")" "$([[ $(cat "$d/unit.active") == active ]] && echo device)" ;;
esac
exit 0
Y
chmod +x "$tmp/systemctl"

python3 -I "$root/tests/integration/passkeys.d/browser.py" "$root" "$bin" "$window" "$tmp"
status=$?
((status == 0)) || { echo "FAIL $name"; sed 's/^/  /' "$tmp"/*.err 2>/dev/null | tail -40; exit 1; }
echo "PASS $name"
