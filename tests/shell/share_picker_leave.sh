#!/usr/bin/env bash
# The one share the person has already chosen (docs/specs/system-dialogs.md SP11, ADR-0118): the display they connect without wires. The real
# SharePicker service under the real Quickshell (share_picker_ipc.d/probe.qml, offscreen) with the real stand-in, on a private session bus where
# share_picker_leave.d/portal.py is the portal and xdph. The program of ours is a shell of this test, its request made by a process it started
# (as AirPlay's is) or by itself.
#   1 no leave: every request opens the picker, a program of ours or not;
#   2 with a leave, the request of the process of ours is answered at once, without the picker, with the display chosen and no flag of a lasting
#     choice; the next one of the same process opens the picker: once;
#   3 so for the request of a process it started;
#   4 another program's request opens the picker as ever, nothing chosen, says that it is not the display being connected, and takes nothing of
#     the leave;
#   4b another program asks just after the click, ours a moment later: the picker is the other program's, nothing chosen, and ours is answered after;
#   5 a request that did not come from the portal, with our process's name in its session: the picker, nothing chosen; the leave is gone;
#   6 two requests wait: which one the picker is for is not known, so the picker opens, nothing chosen;
#   7 the leave ends by itself after leaveMs, what the picker says of the display being connected only once it is; a display that is not there is never answered; the session locked: cancelled;
#   8 a call sent to something else than xdph waits for nothing and stops nothing; nor does what waited at an xdph that ended;
#   9 our own program is never given a choice that lasts, whatever is ticked and asked; another program is, while ours runs.
# Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for v in $(compgen -e); do
  case $v in GRASSFIELD_* | QS_*) unset "$v" ;; esac
done
cd "$root"
unset QT_QPA_PLATFORMTHEME
for tool in qs dbus-daemon busctl; do
  command -v $tool >/dev/null || { echo "SKIP: share_picker_leave: $tool is not installed"; exit 0; }
done
python3 -c 'import gi' 2>/dev/null || { echo "SKIP: share_picker_leave: python-gobject is not installed"; exit 0; }
leaf=$(awk -F: '$1 == "0" {print $3}' /proc/self/cgroup | sed 's#.*/##')
[[ -n $leaf ]] || { echo "SKIP: share_picker_leave: this process sits at the root of its cgroup tree (no unit to stand for the shell's)"; exit 0; }
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
base=${TMPDIR:-/tmp}
((${#base} + 13 + 56 <= 107)) || base=/tmp
tmp=$(mktemp -d "$base/gfspl.XXXXXX")
pids=()
cleanup() {
  local p
  for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done
  rm -rf "$tmp"
}
trap cleanup EXIT
mkdir -p "$tmp/run/hypr/gf" "$tmp/cache" "$tmp/state" "$tmp/config" "$tmp/cfg" "$tmp/bin" "$tmp/sysd" "$tmp/stock"
chmod 700 "$tmp/run"

cat >"$tmp/bus.conf" <<XML
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:path=$tmp/run/bus</listen>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>
XML
dbus-daemon --config-file="$tmp/bus.conf" --nofork &
pids+=($!)
for _ in $(seq 50); do [[ -S $tmp/run/bus ]] && break; sleep 0.1; done

for entry in shell/*; do
  [[ $(basename "$entry") == shell.qml ]] || ln -s "$root/$entry" "$tmp/cfg/$(basename "$entry")"
done
cp tests/shell/share_picker_ipc.d/probe.qml "$tmp/cfg/shell.qml"
env=(-u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u GRASSFIELD_SESSION DBUS_SESSION_BUS_ADDRESS="unix:path=$tmp/run/bus" GRASSFIELD_DEV=1
  GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" XDG_RUNTIME_DIR="$tmp/run" XDG_CACHE_HOME="$tmp/cache"
  GRASSFIELD_PICKER_PEER_UNIT="$leaf")
cat >"$tmp/screens.json" <<'JSON'
{"screens": [{"name": "DP-1", "x": 0, "y": 0, "width": 800, "height": 600, "logicalDpi": 96, "dpr": 1}, {"name": "GF-WIRELESS", "x": 800, "y": 0, "width": 640, "height": 480, "logicalDpi": 96, "dpr": 1}]}
JSON
env "${env[@]}" QT_QPA_PLATFORM="offscreen:configfile=$tmp/screens.json" QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" \
  timeout 400 qs -p "$tmp/cfg" --no-color >"$tmp/shell.log" 2>&1 &
shell=$!
pids+=("$shell")
for _ in $(seq 150); do grep -q 'picker-probe: ready' "$tmp/shell.log" && break; sleep 0.1; done
grep -q 'picker-probe: ready .*GF-WIRELESS.* idle' "$tmp/shell.log" || { echo "FAIL: share_picker_leave: the probe shell did not come up"; tail -20 "$tmp/shell.log"; exit 1; }
ipc() { env "${env[@]}" timeout 5 qs ipc -p "$tmp/cfg" call "$@" 2>&1; }
state() { ipc picker status | python3 -I -c 'import json, sys; d = json.load(sys.stdin); print(sys.argv[1] % d)' "$1"; }

# The stand-in as xdph starts it: its stock picker is a recorder, its hyprctl lists the two displays, its systemctl knows the probe.
printf '#!/bin/sh\necho ran >>"%s/stock.ran"\n' "$tmp" >"$tmp/stock/hyprland-share-picker"
printf '#!/bin/sh\n[ "$1 $2 $3 $4" = "--user show --property=MainPID --value" ] || exit 3\nread -r main _ </proc/%s/task/%s/children 2>/dev/null\necho "${main:-0}"\n' "$shell" "$shell" >"$tmp/sysd/systemctl"
printf '#!/bin/sh\n[ "$1 $2" = "-j monitors" ] || exit 1\necho %q\n' '[{"name": "DP-1", "width": 800, "height": 600, "scale": 1, "transform": 0, "solitaryBlockedBy": []}, {"name": "GF-WIRELESS", "width": 640, "height": 480, "scale": 1, "transform": 0, "solitaryBlockedBy": []}]' >"$tmp/sysd/hyprctl"
sed -e "s|^STOCK_DIR = \"/usr/bin\"\$|STOCK_DIR = \"$tmp/stock\"|" -e "s|^SYSTEMCTL = \"/usr/bin/systemctl\"\$|SYSTEMCTL = \"$tmp/sysd/systemctl\"|" \
  packaging/session-bin/hyprland-share-picker >"$tmp/bin/picker"
cat >"$tmp/bin/stand-in" <<SH
#!/bin/sh
XDPH_WINDOW_SHARING_LIST="" exec "$tmp/bin/picker" --allow-token
SH
chmod +x "$tmp"/bin/* "$tmp"/sysd/* "$tmp"/stock/*
env "${env[@]}" GRASSFIELD_SHELL_DIR="$tmp/cfg" PATH="$tmp/sysd:$PATH" python3 -I tests/shell/share_picker_leave.d/portal.py "$tmp/bin/stand-in" >"$tmp/portal.log" 2>&1 &
portal=$!
pids+=("$portal")
for _ in $(seq 100); do grep -q ready "$tmp/portal.log" && break; sleep 0.1; done
grep -q ready "$tmp/portal.log" || { echo "FAIL: share_picker_leave: the pretend portal did not start"; cat "$tmp/portal.log"; exit 1; }
# The shell's own reading of the bus has started.
for _ in $(seq 50); do busctl --address="unix:path=$tmp/run/bus" list 2>/dev/null | grep -c busctl | grep -qv '^[01]$' && break; sleep 0.1; done
sleep 0.5

call=(busctl --address="unix:path=$tmp/run/bus" --timeout=60 call org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop)
# A program waits for a word, then asks for the screen: `app direct` by itself, `app child` by a process it starts. Sets `app`, its process.
app() { # direct|child [how long it would keep the choice]
  local keep=${2:-x}
  rm -f "$tmp/go" "$tmp/answer"
  mkfifo "$tmp/go"
  if [[ $1 == direct ]]; then
    (read -r _ <"$tmp/go"; exec "${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s "$keep" >"$tmp/answer" 2>&1) &
  else
    (read -r _ <"$tmp/go"; "${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s "$keep" >"$tmp/answer" 2>&1; :) &
  fi
  app=$!
}
go() { echo go >"$tmp/go"; }
answered() { local i; for ((i = 0; i < 80; i++)); do [[ -s $tmp/answer ]] && break; sleep 0.05; done; cat "$tmp/answer" 2>/dev/null; }
shown() { local i; for ((i = 0; i < 100; i++)); do [[ $(state '%(shown)s') == True ]] && return 0; sleep 0.05; done; return 1; }
# Presses Share on the display DP-1 in the picker, and waits for the end of that request (the next one may come at once).
press() {
  local i was
  was=$(ipc picker status | grep -o '"cookie":[0-9]*' | head -1 || true)
  ipc picker choose screen DP-1 no >/dev/null
  for ((i = 0; i < 60; i++)); do [[ $(ipc picker status | grep -o '"cookie":[0-9]*' | head -1 || true) != "$was" ]] && return 0; sleep 0.05; done
  echo "a request did not end" >&2
}
# What the open picker has chosen, and what it says of the display being connected.
panel() { ipc probe panel | python3 -I -c 'import json, sys; d = json.load(sys.stdin)["now"]; print("[%s] %s" % (d["chosen"], "not it" if "It is not the wireless" in d["message"] else "maybe" if "It may not be the wireless" in d["message"] else "ours" if d["message"].startswith("The wireless") else "-"))'; }
ours='s "[SELECTION]/screen:GF-WIRELESS"'
chosen='s "[SELECTION]/screen:DP-1"'

app direct
go
desc="1 no leave: the picker opens, nothing chosen beforehand"
check shown
check test "$(panel)/$(state '%(leave)s')" == "[] -/False"
press
check test "$(answered)" == "$chosen"

app direct
ipc probe allow GF-WIRELESS "$app" >/dev/null
go
desc="2 the process of ours, just after the click: answered with the display chosen, no lasting flag"
check test "$(answered)" == "$ours"
desc="2 the picker did not open, and the leave is used up"
check test "$(state '%(popup)s/%(open)s/%(leave)s')" == /False/False
app direct
go
desc="2 the next request opens the picker"
check shown
press

app child
ipc probe allow GF-WIRELESS "$app" >/dev/null
go
desc="3 the request of a process that ours started"
check test "$(answered)" == "$ours"
check test "$(state '%(popup)s/%(leave)s')" == /False

app direct
other=$app
sleep 30 &
mine=$!
pids+=("$mine")
ipc probe allow GF-WIRELESS "$mine" >/dev/null
go
desc="4 another program's request: the picker, as ever, nothing chosen beforehand"
check shown
check test "$(panel)" == "[] not it"
desc="4 what the person chooses there is that program's answer; the leave stays for ours"
press
check test "$(answered)/$(state '%(leave)s')" == "$chosen/True"
wait "$other" 2>/dev/null || true

# 4b: the picker that opens first is the other program's.
for delay in 0 0.05 0.2; do
  app direct
  ipc probe hold GF-WIRELESS "$app" >/dev/null
  rm -f "$tmp/other"
  "${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s x >"$tmp/other" 2>&1 &
  other=$!
  sleep "$delay"
  go
  desc="4b another program asks at the click, ours ${delay} s later: its picker, nothing chosen"
  check shown
  first=$(panel)
  check test "${first%% *}" == "[]"
  ipc picker choose screen DP-1 no >/dev/null
  desc="4b ... then ours is answered, with its display (${delay} s, the picker said: ${first#* })"
  check test "$(answered)" == "$ours"
  wait "$other" 2>/dev/null || true
  check test "$(cat "$tmp/other")" == "$chosen"
done

# 5: the session names a connection of the process the leave is for (here the pretend portal's own), and the request comes from another one.
rm -f "$tmp/answer"
name=$(busctl --address="unix:path=$tmp/run/bus" call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus GetNameOwner s org.freedesktop.portal.Desktop | sed -n 's/^s "\(.*\)"$/\1/p')
ipc probe hold GF-WIRELESS "$portal" >/dev/null
"${call[@]}" site.grassfield.Test Forge s "$name" >"$tmp/answer" 2>&1 &
desc="5 a request that did not come from the portal: the picker, nothing chosen, nothing answered"
check shown
check test "$(panel)/$(state '%(leave)s')" == "[] maybe/False"
check test ! -s "$tmp/answer"
press

# 6: ours and another one come while the picker is open for a third.
waits() { local i; for ((i = 0; i < 60; i++)); do [[ $(state '%(asks)s' | grep -o cookie | wc -l) == "$1" ]] && return 0; sleep 0.05; done; return 1; }
"${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s x >/dev/null 2>&1 &
shown || true
app direct
go
waits 2 || true
"${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s x >/dev/null 2>&1 &
waits 3 || true
ipc probe hold GF-WIRELESS "$app" >/dev/null
press
desc="6 two requests wait: which one the picker is for is not known, the picker opens"
check shown
check test "$(panel)" == "[] maybe"
press
desc="6 the one after it is another program's: the picker too, nothing chosen"
check shown
check test "$(panel)" == "[] not it"
press
answered >/dev/null

app direct
ipc probe allow DP-9 "$app" >/dev/null
go
desc="7 a display that is not there: the picker"
check shown
press
app direct
ipc probe allow GF-WIRELESS "$app" >/dev/null
ipc probe runs "$app" >/dev/null
sleep 10.2
"${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s x >/dev/null 2>&1 &
desc="7 10 s after the click, the display still connecting (its code is typed): another program's picker says that it is not the display"
check shown
check test "$(panel)/$(state '%(leave)s')" == "[] not it/False"
press
go
desc="7 10 s after the click the leave is over: the picker, for ours too"
check shown
check test "$(panel)" == "[] ours"
press
answered >/dev/null
ipc probe connected >/dev/null
"${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s x >/dev/null 2>&1 &
desc="7 the display is connected: another program's picker as for any app"
check shown
check test "$(panel)" == "[] -"
press
ipc probe runs 0 >/dev/null
app direct
ipc probe allow GF-WIRELESS "$app" >/dev/null
ipc probe lock on >/dev/null
go
desc="7 the session locked: nothing is shared"
check test "$(answered)" == 's "refused 1"'
ipc probe lock off >/dev/null

# 8: calls that xdph has not to answer.
count() { state '%(asks)s' | grep -o cookie | wc -l; }
for to in org.freedesktop.DBus org.freedesktop.portal.Desktop; do
  busctl --address="unix:path=$tmp/run/bus" --timeout=1 call $to /x org.freedesktop.impl.portal.ScreenCast SelectSources >/dev/null 2>&1 || true
done
sleep 0.3
desc="8 a call sent to something else than xdph is not one that waits"
check test "$(count)" == 0
app direct
ipc probe hold GF-WIRELESS "$app" >/dev/null
go
desc="8 ... and ours is answered"
check test "$(answered)" == "$ours"
"${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s x >/dev/null 2>&1 &
shown || true
"${call[@]}" org.freedesktop.portal.ScreenCast SelectSources s x >/dev/null 2>&1 &
waits 2 || true
before=$(state '%(backend)s')
busctl --address="unix:path=$tmp/run/bus" call org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop site.grassfield.Test Again >/dev/null
ipc picker cancel >/dev/null 2>&1 || true
ipc probe sheet on >/dev/null
ipc probe sheet off >/dev/null
for ((i = 0; i < 40; i++)); do [[ $(state '%(backend)s') != "$before" && $(count) == 0 ]] && break; sleep 0.05; done
desc="8 xdph that ended: what waited there waits no more"
check test "$(count)" == 0
app direct
ipc probe hold GF-WIRELESS "$app" >/dev/null
go
desc="8 ... and ours is answered by the new one"
check test "$(answered)" == "$ours"

ipc probe connected >/dev/null
# 9: no leave, and our own program's request: the person answers, and it does not last.
box() { ipc probe panel | python3 -I -c 'import json, sys; print(json.load(sys.stdin)["now"]["offered"])'; }
for keep in x 1 2; do
  app direct "$keep"
  ipc probe runs "$app" >/dev/null
  go
  desc="9 our own program asks (it would keep the choice: $keep): the picker says so, without Remember this choice"
  check shown
  check test "$(panel)/$(box)" == "[] ours/False"
  ipc picker choose screen DP-1 remember >/dev/null
  desc="9 ... and the answer has no lasting flag"
  check test "$(answered)" == "$chosen"
done
sleep 30 &
mine=$!
pids+=("$mine")
ipc probe runs "$mine" >/dev/null
app direct 2
go
desc="9 another program while ours runs: Remember this choice is there, and counts"
check shown
check test "$(panel)/$(box)" == "[] -/True"
ipc picker choose screen DP-1 remember >/dev/null
check test "$(answered)" == 's "[SELECTION]r/screen:DP-1"'
ipc probe runs 0 >/dev/null

desc="the stock picker never ran; no error of the shell"
check bash -c '[[ $(cat "$1/stock.ran" 2>/dev/null | wc -l) == 0 ]] && ! grep -E "TypeError|ReferenceError" "$1/shell.log"' _ "$tmp"
exit $fail
