#!/usr/bin/env bash
# A lost event stream is noticed, and a slow compositor is not taken for one (stability audit of 2026-12-30, ST-C01). Hyprland
# drops a subscriber of its event socket whose queue overflows; Quickshell 0.3.2 gives no sign of it and cannot connect again,
# so the shell kept drawing and beating while windows, desktops, the focus and the keys no longer reached it. The shell now
# asks Hyprland for an echo on a rhythm (shell/platform/EventEcho.js, EventStreamCheck.qml) and, in a session, exits with
# status 75 after two echoes in a row that Hyprland confirmed and that never arrived: systemd starts it again.
# The real Compositor singleton runs offscreen against a fake Hyprland (event_stream.d/fakehypr.py), the echo on a short rhythm:
#   alive     every echo comes back: the shell stays (and the fake saw several echoes);
#   deaf      one echo comes back, then the fake drops the subscriber and goes on confirming: the shell exits with 75, and
#             never subscribed again by itself;
#   slow      one echo comes back, then the fake answers nothing: the shell stays, and at most one echo waits at a time;
#   unproved  the fake confirms every echo and writes none: the shell stays (an "ok" alone proves nothing);
#   latelua   the fake says that it speaks Lua only after the shell's first echo left in the classic syntax, and refuses that
#             one: the refusal of an echo sent before the syntax was known does not stop the check (it did: the stream was
#             then never watched for the whole session).
# Plain shell test (headless): PASS/FAIL lines, exit non-zero on failure. SKIP without Quickshell.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
unset QT_QPA_PLATFORMTHEME
command -v qs >/dev/null || { echo "SKIP: event_stream_lost: Quickshell (qs) is not installed"; exit 0; }
fail=0
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/event-stream.XXXXXX")
# The runtime folder (the fake Hyprland's sockets) under a short base: a Unix socket path holds at most 107 bytes.
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
fake=""
trap '[[ -n $fake ]] && kill "$fake" 2>/dev/null; rm -rf "$tmp" "$rt"' EXIT
mkdir -p "$tmp/cache" "$tmp/state" "$tmp/config" "$tmp/cfg"
chmod 700 "$rt" "$tmp/cache"
for entry in shell/*; do
  [[ $(basename "$entry") == shell.qml ]] || ln -s "$root/$entry" "$tmp/cfg/$(basename "$entry")"
done
cp tests/shell/event_stream.d/probe.qml "$tmp/cfg/shell.qml"
ui/i18n/build-direct.sh >/dev/null

# run MODE: the probe against the fake in that mode; sets `status` (the shell's exit status), `out` (its output) and `hlog`.
run() {
  local mode=$1 sig=gf-event-stream-$1
  hlog=$tmp/hypr-$mode.log
  mkdir -p "$rt/hypr/$sig"
  python3 -I tests/shell/event_stream.d/fakehypr.py "$rt/hypr/$sig" "$hlog" "$mode" &
  fake=$!
  for _ in $(seq 50); do [[ -S $rt/hypr/$sig/.socket2.sock && -S $rt/hypr/$sig/.socket.sock ]] && break; sleep 0.1; done
  out=$(env -u WAYLAND_DISPLAY -u GRASSFIELD_SESSION -u DBUS_SESSION_BUS_ADDRESS GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$tmp/state" \
    GRASSFIELD_CONFIG_HOME="$tmp/config" HYPRLAND_INSTANCE_SIGNATURE="$sig" XDG_RUNTIME_DIR="$rt" XDG_CACHE_HOME="$tmp/cache" \
    QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" GRASSFIELD_LANG=en timeout 60 qs -p "$tmp/cfg" --no-color 2>&1)
  status=$?
  kill "$fake" 2>/dev/null
  wait "$fake" 2>/dev/null
  fake=""
  touch "$hlog"
}
alive() { grep -o 'event-stream: ALIVE.*' <<<"$out" | head -1; }
echoes() { grep -c '^echo ' "$hlog"; }
subscribers() { grep -c '^subscriber ' "$hlog"; }

run alive
line=$(alive)
if ((status == 0)) && [[ $line == *"proved=true misses=0 lost=false" ]] && (($(echoes) >= 5)); then echo "PASS: event_stream_lost a stream that echoes is kept ($(echoes) echoes)"
else echo "FAIL: event_stream_lost alive: exit status $status, ${line:-no result}, $(echoes) echoes"; echo "$out" | tail -15; fail=1; fi

run deaf
if ((status == 75)) && grep -q "the compositor's event stream is lost" <<<"$out" && [[ -z $(alive) ]]; then echo "PASS: event_stream_lost a dropped subscriber exits with status 75 after two confirmed echoes that never came"
else echo "FAIL: event_stream_lost deaf: exit status $status (75 expected), ${line:-}"; echo "$out" | tail -15; fail=1; fi
# What the correction rests on: Quickshell does not subscribe again by itself. If this ever fails, Quickshell learned to, and
# the exit can go.
if (($(subscribers) == 1)); then echo "PASS: event_stream_lost Quickshell did not subscribe again after the drop"
else echo "FAIL: event_stream_lost deaf: $(subscribers) subscriptions (1 expected: Quickshell reconnects now?)"; fail=1; fi
if (($(grep -c "none was read" <<<"$out") == 2)); then echo "PASS: event_stream_lost two misses are said before the exit"
else echo "FAIL: event_stream_lost deaf: $(grep -c "none was read" <<<"$out") miss lines (2 expected)"; echo "$out" | tail -15; fail=1; fi

run slow
line=$(alive)
if ((status == 0)) && [[ $line == *"proved=true misses=0 lost=false" ]]; then echo "PASS: event_stream_lost a compositor that does not answer is not taken for a lost stream"
else echo "FAIL: event_stream_lost slow: exit status $status, ${line:-no result}"; echo "$out" | tail -15; fail=1; fi
# 7 s, one answered echo, then one unanswered echo per 0.8 s of waiting at most: never one per 0.4 s tick.
if (($(echoes) >= 3 && $(echoes) <= 10)); then echo "PASS: event_stream_lost one echo waits at a time ($(echoes) requests in 7 s)"
else echo "FAIL: event_stream_lost slow: $(echoes) echo requests (3 to 10 expected)"; fail=1; fi

run unproved
line=$(alive)
if ((status == 0)) && [[ $line == *"proved=false misses=0 lost=false" ]] && (($(echoes) >= 5)); then echo "PASS: event_stream_lost an echo that never once came back is not judged"
else echo "FAIL: event_stream_lost unproved: exit status $status, ${line:-no result}, $(echoes) echoes"; echo "$out" | tail -15; fail=1; fi

run latelua
line=$(alive)
classic=$(grep -c '^classic$' "$hlog")
if ((status == 0 && classic >= 1)) && [[ $line == *"refused=false proved=true misses=0 lost=false" ]] && (($(echoes) >= 3)); then
  echo "PASS: event_stream_lost an echo refused before the syntax was known does not stop the check ($classic refused, then $(echoes) echoes)"
else echo "FAIL: event_stream_lost latelua: exit status $status, ${line:-no result}, $classic classic echoes refused (1 or more expected), $(echoes) Lua echoes"; echo "$out" | grep -v PeerClosedError | tail -15; fail=1; fi
exit $fail
