#!/usr/bin/env bash
# Records, in the NESTED instance, the Hyprland event sequences of an app activating a parked window in both orders, as fixtures for
# tests/unit/tst_showdesktopreplay.qml, and checks that Hyprland still posts the two orders the flow is written for (this is the
# nested test that notices Hyprland changing them). Bare command, nested session only (scripts/dev/nested-up.sh first).
# Usage: tests/shell/show_desktop_record.sh [--write]   (--write: replace tests/unit/fixtures/showdesktop/*.json, which is how they
# were made and what to do when this test fails after a Hyprland update; without it the recordings go to a temporary directory)
#
#   dispatcher.json: windows A, B (gf-sd-main) and C (gf-sd-other) on one Space, C focused, Show Desktop on, then the focus dispatcher
#                    (hl.dsp.focus) on the parked A (recorded from Hyprland 0.57.2, which names C first, then A, and shows the workspace
#                    once more while the windows go back; dispatcher-0.56.json is the order of 0.56.2, kept: the flow takes both);
#   xdgact.json:     the same plus a window X (tests/tools/xdgact) that, while parked, activates itself with an xdg_activation_v1
#                    token (SIGUSR1): a real client request.
# Each file: {scenario, focusBefore, window, windows: [{address, workspace, x, y, class}], events: [{t, name, data}]} where t is
# ms since the trigger and the events are those between the trigger and 3 s later (including what the running shell caused). The
# window title of "activewindow" and "openwindow" events is dropped (a terminal's title carries the user, the host and the working directory: no
# personal data goes into a fixture); the window list has class and address only.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
dev=$root/.dev
tmp=$(mktemp -d "${TMPDIR:-/tmp}/sdrec.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
if [[ ${1:-} == --write ]]; then out=$root/tests/unit/fixtures/showdesktop; else out=$tmp; fi
# shellcheck source=../../scripts/dev/pidfile.sh
. "$root/scripts/dev/pidfile.sh"
dev_nested_target "$dev" || { echo "SKIP show_desktop_record: no nested session of this tree (scripts/dev/nested-up.sh, as a bare command)"; exit 0; }
sock=$DEV_NESTED_SOCK sig=$DEV_NESTED_SIG
main=$(cat "$dev/main.instance" 2>/dev/null || true)
[[ $sig != "$main" && $sock != "${WAYLAND_DISPLAY:-}" ]] || { echo "record: refusing the main session"; exit 2; }
shell_pid=$(dev_live_pid "$dev/shell.pid" || true)
[[ -n $shell_pid ]] && kill -0 "$shell_pid" 2>/dev/null || { echo "record: grassfield-shell is not running"; exit 2; }
mkdir -p "$out"

hq() { HYPRLAND_INSTANCE_SIGNATURE=$sig timeout 5 hyprctl -j "$@"; }
nest() { "$root/scripts/nestctl" "$@"; }
ipc() { WAYLAND_DISPLAY=$sock HYPRLAND_INSTANCE_SIGNATURE=$sig timeout 5 qs ipc --pid "$shell_pid" call "$@" >/dev/null 2>&1; }
pids=()
cleanup() {
  local p pid
  for p in "${pids[@]}"; do kill -- "-$p" 2>/dev/null; done
  for pid in $(hq clients | jq -r '.[] | select(.class | startswith("gf-sd-")) | .pid'); do kill "$pid" 2>/dev/null; done
  rm -rf "$tmp"
}
trap cleanup EXIT
open_foot() {
  local count
  count=$(windows)
  WAYLAND_DISPLAY=$sock setsid "$root/scripts/dev/isolated.sh" foot --app-id "$1" >/dev/null 2>&1 </dev/null &
  pids+=($!)
  more_than "$count"
}
# The test's windows, and a wait until there is one more (15 s at most).
windows() { hq clients | jq '[.[] | select(.class | startswith("gf-sd-"))] | length'; }
more_than() { local n; for n in $(seq 1 75); do (($(windows) > $1)) && { sleep 0.5; return 0; }; sleep 0.2; done; return 1; }
open_xdgact() {
  local count at n
  count=$(windows)
  setsid "$root/scripts/dev/isolated.sh" "$root/tests/tools/xdgact/xdgact.sh" gf-sd-act >"$tmp/xdgact.log" 2>&1 </dev/null &
  pids+=($!)
  more_than "$count"
  # A click in it: its request carries the serial of an input it received, without which Hyprland 0.57 only marks it urgent.
  for n in 1 2 3 4 5; do
    at=$(hq clients | jq -r --argjson m "$(hq monitors | jq -c '.[] | select(.name == "GF-REF") | [.x, .y]')" \
      '[.[] | select(.class == "gf-sd-act")][0] | "\(.at[0] - $m[0] + (.size[0] / 2 | floor)) \(.at[1] - $m[1] + (.size[1] / 2 | floor))"')
    # shellcheck disable=SC2086 # two numbers
    "$root/scripts/dev/pointer.sh" output GF-REF abs $at sleep 200 click sleep 300 >/dev/null 2>&1
    grep -q '^clicked' "$tmp/xdgact.log" && return
  done
  echo "record: the window that activates itself got no click"
}
addr_of() { hq clients | jq -r --arg c "$1" '[.[] | select(.class == $c)][0].address'; }
record() { # <scenario> <trigger: dispatcher|xdgact>
  local scenario=$1 trigger=$2 window target
  "$root/scripts/dev/pointer.sh" output GF-REF abs 200 200 >/dev/null 2>&1
  sleep 0.6
  # X first: Hyprland gives the focus to the last window parked, and the activation of the focused window is a no-op
  [[ $trigger == xdgact ]] && open_xdgact
  open_foot gf-sd-main
  open_foot gf-sd-main
  open_foot gf-sd-other
  nest dispatch "hl.dsp.focus({ window = \"address:$(addr_of gf-sd-other)\" })" >/dev/null 2>&1
  sleep 0.8
  local focus_before windows
  focus_before=$(hq activewindow | jq -r '.address')
  windows=$(hq clients | jq -c '[.[] | select(.class | startswith("gf-sd-")) | {address, workspace: .workspace.id, x: .at[0], y: .at[1], class}]')
  ipc windows showDesktop
  # Show Desktop is done: every window is parked, none has the focus, and nothing moves for a second (15 s at most). A
  # recording begun before held the end of Show Desktop itself.
  local n last="" now quiet=0
  for n in $(seq 1 75); do
    now=$(hq clients | jq -c '[.[] | select(.class | startswith("gf-sd-")) | [.address, .workspace.name]]')$(hq activewindow | jq -r '.address // ""')
    if [[ $now == "$last" && $now == *] ]] && jq -e 'all(.[1] == "special:desktop")' <<<"${now%]*}]" >/dev/null 2>&1; then quiet=$((quiet + 1)); else quiet=0; fi
    ((quiet >= 5)) && break
    last=$now
    sleep 0.2
  done
  if [[ $trigger == xdgact && $(hq activewindow | jq -r '.class') == gf-sd-act ]]; then echo "record: the window that activates itself is the focused one: nothing to record"; exit 2; fi
  python3 -I "$root/tests/tools/hypr-events.py" "$sig" 3 "activewindow,activewindowv2,activespecial,activespecialv2,workspace,workspacev2,focusedmon,focusedmonv2,openwindow,closewindow,movewindowv2,urgent" >"$tmp/events.jsonl" &
  local lp=$!
  sleep 0.5
  if [[ $trigger == dispatcher ]]; then
    window=$(addr_of gf-sd-main)
    nest dispatch "hl.dsp.focus({ window = \"address:$window\" })" >/dev/null 2>&1
  else
    window=$(hq clients | jq -r '[.[] | select(.class == "gf-sd-act")][0].address')
    kill -USR1 "$(hq clients | jq -r '[.[] | select(.class == "gf-sd-act")][0].pid')"
  fi
  wait "$lp"
  # t is relative to the first event after the trigger
  jq -s --arg scenario "$scenario" --arg fb "$focus_before" --arg w "$window" --argjson windows "$windows" '
    (map(select(.ready | not))) as $ev
    | ($ev | if length > 0 then .[0].t else 0 end) as $t0
    | {scenario: $scenario, focusBefore: $fb, window: $w, windows: $windows, events: ($ev | map({t: (.t - $t0), name: .name, data: (if .name == "activewindow" then ((.data | split(",")[0]) + ",") elif .name == "openwindow" then ((.data | split(",")[0:3] | join(",")) + ",") else .data end)}))}' \
    "$tmp/events.jsonl" >"$out/$scenario.json"
  echo "record: $scenario: $(jq '.events | length' "$out/$scenario.json") events"
  jq -r '.events[] | "  \(.t)ms \(.name) \(.data)"' "$out/$scenario.json"
  # clean up for the next one
  for pid in $(hq clients | jq -r '.[] | select(.class | startswith("gf-sd-")) | .pid'); do kill "$pid" 2>/dev/null; done
  sleep 1.5
}

fails=0
# named <file> before|after: the activewindowv2 that names the window that was asked for comes before, or after, the workspace is shown
named() {
  if jq -e --arg order "$2" '(.window | ltrimstr("0x")) as $w | ([.events[] | .name == "activewindowv2" and .data == $w] | index(true)) as $window
      | ([.events[] | .name == "activespecial" and (.data | startswith("special:desktop,"))] | index(true)) as $shown
      | $window != null and $shown != null and (if $order == "before" then $window < $shown else $window > $shown end)' "$out/$1.json" >/dev/null; then
    echo "PASS: $1: the window that was asked for is named $2 the workspace is shown"
  else
    echo "FAIL: $1: the window that was asked for is not named $2 the workspace is shown (Hyprland changed the order the Show Desktop flow assumes)"
    fails=$((fails + 1))
  fi
}
record dispatcher dispatcher
record xdgact xdgact
named dispatcher after
named xdgact before
[[ $out == "$tmp" ]] || echo "record: wrote $out"
echo "show_desktop_record: $fails failure(s)"
exit $((fails > 0))
