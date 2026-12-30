#!/usr/bin/env bash
# Somebody of a phone's contacts, or a number, called from Search, end to end (cahier R-6.16.10, ADR-0111, docs/specs/connect.md): the real Search and
# the real Connect, offscreen, against a stand-in for grassfield-connect (search_call.d/service.py). Then what the service was told is read, and the
# names are looked for in the shell's log and in what it keeps: who somebody calls is theirs.
# Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for v in $(compgen -e); do
  case $v in GRASSFIELD_* | QS_*) unset "$v" ;; esac
done
cd "$root"
for tool in qs python3; do
  command -v "$tool" >/dev/null || { echo "SKIP: search_call: $tool is not installed"; exit 0; }
done
fail=0
check() { if "$@"; then echo "PASS: search_call: $desc"; else echo "FAIL: search_call: $desc"; fail=1; fi; }
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/search-call.XXXXXX")
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
service=""
cleanup() {
  for pid in $service; do kill "$pid" 2>/dev/null || true; done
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
cp tests/shell/search_call.d/probe.qml "$tmp/cfg/shell.qml"

python3 -I tests/shell/search_call.d/service.py "$rt/connect.sock" "$tmp/told" >"$tmp/ready" 2>"$tmp/service.err" &
service=$!
for _ in {1..100}; do [[ -s $tmp/ready ]] && break; sleep 0.05; done
[[ -s $tmp/ready ]] || { cat "$tmp/service.err"; echo "FAIL: search_call: the stand-in did not start"; exit 1; }
env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent \
  HOME="$tmp/home" GRASSFIELD_DEV=1 GRASSFIELD_CONNECT_SOCKET="$rt/connect.sock" GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" \
  GRASSFIELD_LANG=en LC_ALL=C.UTF-8 QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}" XDG_RUNTIME_DIR="$rt" \
  XDG_CACHE_HOME="$tmp/cache" PIPEWIRE_REMOTE=none QT_QPA_PLATFORM=offscreen timeout 60 qs -p "$tmp/cfg" --no-color >"$tmp/out" 2>&1 || true
sleep 0.2 # the last line reaches the log
desc="1 the probe: $(grep -o 'search-call: .*' "$tmp/out" | head -n 1 || true)"
check grep -q "search-call: PASS" "$tmp/out"
desc="2 the service is given the words, and a number to call only for a row that was chosen or asked for"
check python3 -I - "$tmp/told" <<'PY'
import json, sys
told = [json.loads(line) for line in open(sys.argv[1], encoding="utf-8")]
calls = [(m["phone"], m["number"]) for m in told if m["type"] == "call"]
want = [("AA:BB:CC:DD:EE:0F", "+237699123456"), ("AA:BB:CC:DD:EE:0F", "699000001"), ("AA:BB:CC:DD:EE:10", "112")]
if calls != want:
    sys.exit("called: %r" % calls)
words = [m["words"] for m in told if m["type"] == "people"]
if "ewa" not in words or any(w.startswith("call") for w in words[1:]) or "e" in words:
    sys.exit("asked: %r" % words)
PY
desc="3 no QML error"
check bash -c '! grep -E "TypeError|ReferenceError|Binding loop|Unable to assign|is not a function" "$1"' - "$tmp/out"
desc="4 no name and no number is in the shell's log or in what it keeps"
# The numbers however they are written, not a time of the log that ends in .699.
check bash -c '! grep -rniE "ewa|mensah|699[^0-9]{0,2}(12|00)" "$@"' - <(grep -v "search-call: FAIL" "$tmp/out") "$tmp/state" "$tmp/config" "$tmp/cache" "$rt"
exit $fail
