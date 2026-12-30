#!/usr/bin/env bash
# A steady stream of window events does not keep the window lists on old data (stability audit of 2026-12-30, ST-C11). After
# an event that changes window state the shell reads Hyprland's window data again and tells its lists 100 ms later, and each
# new re-read started those 100 ms again: with one event every 50 to 100 ms the lists were told nothing until the stream
# ended. The wait now has a bound (Compositor.refreshMaxWaitMs, 500 ms).
# The real Compositor singleton runs offscreen against a fake Hyprland (event_stream.d/fakehypr.py) that writes 40 `fullscreen`
# events 70 ms apart; PASS when the lists were told at least once during the first 24 (never, before the bound).
# Plain shell test (headless): PASS/FAIL lines, exit non-zero on failure. SKIP without Quickshell.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
unset QT_QPA_PLATFORMTHEME
command -v qs >/dev/null || { echo "SKIP: window_refresh_wait: Quickshell (qs) is not installed"; exit 0; }
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/window-refresh-wait.XXXXXX")
# The runtime folder (the fake Hyprland's sockets) under a short base: a Unix socket path holds at most 107 bytes.
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
fake=""
trap '[[ -n $fake ]] && kill "$fake" 2>/dev/null; rm -rf "$tmp" "$rt"' EXIT
sig=gf-window-refresh-wait
mkdir -p "$rt/hypr/$sig" "$tmp/cache" "$tmp/state" "$tmp/config" "$tmp/cfg"
chmod 700 "$rt" "$tmp/cache"
for entry in shell/*; do
  [[ $(basename "$entry") == shell.qml ]] || ln -s "$root/$entry" "$tmp/cfg/$(basename "$entry")"
done
cp tests/shell/window_refresh_wait.d/probe.qml "$tmp/cfg/shell.qml"
ui/i18n/build-direct.sh >/dev/null

python3 -I tests/shell/event_stream.d/fakehypr.py "$rt/hypr/$sig" "$tmp/hypr.log" alive "70:40:fullscreen>>1" &
fake=$!
for _ in $(seq 50); do [[ -S $rt/hypr/$sig/.socket2.sock && -S $rt/hypr/$sig/.socket.sock ]] && break; sleep 0.1; done

out=$(env -u WAYLAND_DISPLAY -u GRASSFIELD_SESSION -u DBUS_SESSION_BUS_ADDRESS GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$tmp/state" \
  GRASSFIELD_CONFIG_HOME="$tmp/config" HYPRLAND_INSTANCE_SIGNATURE="$sig" XDG_RUNTIME_DIR="$rt" XDG_CACHE_HOME="$tmp/cache" \
  QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" GRASSFIELD_LANG=en timeout 60 qs -p "$tmp/cfg" --no-color 2>&1)
res=$(grep -o 'window-refresh-wait: \(PASS\|FAIL\).*' <<<"$out" || true)
if [[ $res == "window-refresh-wait: PASS"* ]]; then echo "PASS: window_refresh_wait the lists are told during a steady stream of window events (${res#window-refresh-wait: PASS })"; exit 0; fi
echo "FAIL: window_refresh_wait ${res:-no result}"
echo "$out" | grep -v PeerClosedError | tail -15
exit 1
