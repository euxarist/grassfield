#!/usr/bin/env bash
# The menus of the application Search opened over, end to end (ADR-0067 D-6, docs/specs/command-palette.md slices M2 and M3): the real Search and the
# real MenuBridge, offscreen, against a stand-in for grassfield-menu-bridge (search_menu.d/bridge.py). Then what the bridge was told is read, and
# the labels are looked for in the shell's log and in what it keeps: a menu can name a document.
# Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for v in $(compgen -e); do
  case $v in GRASSFIELD_* | QS_*) unset "$v" ;; esac
done
cd "$root"
for tool in qs python3; do
  command -v "$tool" >/dev/null || { echo "SKIP: search_menu: $tool is not installed"; exit 0; }
done
fail=0
check() { if "$@"; then echo "PASS: search_menu: $desc"; else echo "FAIL: search_menu: $desc"; fail=1; fi; }
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/search-menu.XXXXXX")
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
bridge=""
cleanup() {
  for pid in $bridge; do kill "$pid" 2>/dev/null || true; done
  rm -rf "$tmp" "$rt"
}
trap cleanup EXIT
mkdir -p "$tmp/cfg/search" "$tmp/home" "$tmp/state" "$tmp/config"
mkdir -m 700 "$tmp/cache"
for entry in shell/* shell/search/*; do
  case $entry in shell/shell.qml | shell/search | shell/search/SearchPanel.qml) ;; *) ln -s "$root/$entry" "$tmp/cfg/${entry#shell/}" ;; esac
done
# The panel needs a layer-shell backend (offscreen has none).
cp tests/shell/search_details/search/SearchPanel.qml "$tmp/cfg/search/"
cp tests/shell/search_menu.d/probe.qml "$tmp/cfg/shell.qml"

python3 -I tests/shell/search_menu.d/bridge.py "$rt/bridge.sock" "$tmp/told" >"$tmp/ready" 2>"$tmp/bridge.err" &
bridge=$!
for _ in {1..100}; do [[ -s $tmp/ready ]] && break; sleep 0.05; done
[[ -s $tmp/ready ]] || { cat "$tmp/bridge.err"; echo "FAIL: search_menu: the stand-in did not start"; exit 1; }
env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent \
  HOME="$tmp/home" GRASSFIELD_DEV=1 GRASSFIELD_MENU_BRIDGE_SOCKET="$rt/bridge.sock" GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" \
  GRASSFIELD_LANG=en LC_ALL=C.UTF-8 QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}" XDG_RUNTIME_DIR="$rt" \
  XDG_CACHE_HOME="$tmp/cache" PIPEWIRE_REMOTE=none QT_QPA_PLATFORM=offscreen timeout 60 qs -p "$tmp/cfg" --no-color >"$tmp/out" 2>&1 || true
sleep 0.2 # the last line reaches the log
desc="1 the probe: $(grep -o 'search-menu: .*' "$tmp/out" | head -n 1 || true)"
check grep -q "search-menu: PASS" "$tmp/out"
grep -q "search-menu: PASS" "$tmp/out" || grep -v hyprland.ipc "$tmp/out" | tail -n 20
told() { python3 -I - "$1"; }
desc="2 the bridge was asked for each empty title once and for no submenu, and each choice came once, before its menu closed"
check told "$tmp/told" <<'PY'
import json, sys
told = [json.loads(line) for line in open(sys.argv[1], encoding="utf-8")]
said = [(m["type"], m["window"], m.get("id")) for m in told if m["type"] in ("open", "close", "about-to-show", "activate")]
want = [("open", "1a", None), ("activate", "1a", 12), ("close", "1a", None), ("open", "1a", None), ("close", "1a", None),
        ("open", "2b", None), ("about-to-show", "2b", 1), ("about-to-show", "2b", 3), ("activate", "2b", 2), ("close", "2b", None)]
if said != want:
    sys.exit("told: %r" % said)
PY
desc="3 no label is in the shell's log or in what it keeps"
check bash -c '! grep -rniE "snail|divorce|rename tab" "$@"' - <(grep -v "search-menu: FAIL" "$tmp/out") "$tmp/state" "$tmp/config" "$tmp/cache" "$rt"
exit $fail
