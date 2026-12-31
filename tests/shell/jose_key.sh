#!/usr/bin/env bash
# José's key end to end (ADR-0123 D-5 and D-6, docs/specs/jose.md section 6): the real Jose, his panel, copied-text.sh, LocalModel and the real curl, offscreen, against
# stand-ins for wl-paste, the dictation tool (jose_key.d) and Ollama (search_ask.d/ollama.py): a tap, a long press, the selected text, the words that are said. Then what each was asked
# is read. The network as in jose_key.sh. Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for v in $(compgen -e); do
  case $v in GRASSFIELD_* | QS_*) unset "$v" ;; esac
done
cd "$root"
for tool in qs curl python3; do
  command -v "$tool" >/dev/null || { echo "SKIP: jose_key: $tool is not installed"; exit 0; }
done
lo=""
if [[ ${1:-} == inside ]]; then
  lo=lo
elif unshare --user --map-current-user --net true 2>/dev/null; then
  exec unshare --user --map-current-user --net --keep-caps bash "$0" inside
elif ! python3 -c 'import socket; socket.create_server(("127.0.0.1", 11434)).close()' 2>/dev/null; then
  echo "SKIP: jose_key: port 11434 is in use here and no network namespace is allowed"
  exit 0
fi
fail=0
check() { if "$@"; then echo "PASS: jose_key: $desc"; else echo "FAIL: jose_key: $desc"; fail=1; fi; }
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/jose-key.XXXXXX")
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
server=""
cleanup() {
  for pid in $server; do kill "$pid" 2>/dev/null || true; done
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
cp tests/shell/jose_key.d/probe.qml "$tmp/cfg/shell.qml"

mkdir -p "$tmp/clip" "$tmp/bin"
cp tests/shell/jose_key.d/wl-paste "$tmp/bin/"
printf '{"version": 1}' >"$tmp/config/grassfield.json"

proxy=18945 elsewhere=18946
python3 -I tests/shell/search_ask.d/ollama.py "$tmp/seen" "$proxy" "$elsewhere" $lo >"$tmp/ready" 2>"$tmp/server.err" &
server=$!
for _ in {1..100}; do [[ -s $tmp/ready ]] && break; sleep 0.05; done
[[ -s $tmp/ready ]] || { cat "$tmp/server.err"; echo "FAIL: jose_key: the stand-in did not start"; exit 1; }
p=http://127.0.0.1:$proxy
env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u no_proxy -u NO_PROXY http_proxy=$p https_proxy=$p all_proxy=$p HTTP_PROXY=$p HTTPS_PROXY=$p \
  ALL_PROXY=$p DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent HOME="$tmp/home" GRASSFIELD_DEV=1 \
  GRASSFIELD_LOCAL_MODEL=1 GF_CLIP="$tmp/clip" GRASSFIELD_DICTATION="$root/tests/shell/jose_key.d/dictation" PATH="$tmp/bin:$PATH" GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" \
  GRASSFIELD_LANG=en LC_ALL=C.UTF-8 QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}" XDG_RUNTIME_DIR="$rt" \
  XDG_CACHE_HOME="$tmp/cache" PIPEWIRE_REMOTE=none QT_QPA_PLATFORM=offscreen timeout 60 qs -p "$tmp/cfg" --no-color >"$tmp/out" 2>&1 || true
sleep 0.3 # the last closed connection reaches the log
desc="1 the probe: $(grep -o 'jose-key: .*' "$tmp/out" | head -n 1 || true)"
check grep -q "jose-key: PASS" "$tmp/out"
grep -q "jose-key: PASS" "$tmp/out" || grep -v hyprland.ipc "$tmp/out" | tail -n 20
seen() { python3 -I - "$1" "$2"; }
desc="2 the selected text goes with the one question it was given for, and nothing went before"
check seen "$tmp/seen" requests <<'PY'
import json, sys
entries = [json.loads(l) for l in open(sys.argv[1], encoding="utf-8")]
bodies = [json.loads(e["body"]) for e in entries if e["at"] == "ollama" and e["body"]]
if len(bodies) != 2:
    sys.exit("requests: %r" % bodies)
first = json.dumps(bodies[0], ensure_ascii=False)
if first.count("It has land around it.") != 1 or "make it shorter" not in first or "hunter2" in json.dumps(bodies):
    sys.exit("first: %s" % first)
last = bodies[1]["messages"]
if last[-1] != {"role": "user", "content": "What is a lake"}:
    sys.exit("last: %r" % last)
PY
desc="3 the selection is read when the panel opens by the key, a password's text never, the clipboard never"
check seen "$tmp/clip/asked" reads <<'PY'
import sys
types, text = "--primary --list-types", "--primary --no-newline --type text/plain;charset=utf-8"
asked = open(sys.argv[1], encoding="utf-8").read().splitlines()
# Two openings over a text, one over a password, the others over nothing, and the last two over an app that is known a moment later, then over another.
if asked[:7] != [types, text, types, types, text, types, types] or set(asked[7:-6]) != {types} or asked[-6:] != [types, text, types] * 2:
    sys.exit("asked: %r" % asked)
PY
desc="4 the microphone opens for a long press alone, once Dictation is on, and every opening is closed, in order, even when the tool is slow to say that it has started; without its field, by a cancel"
check bash -c '[[ $(tr "\n" " " <"$1/dictation") == "start stop start cancel start stop cancel start cancel start stop stop stop " && ! -e $1/early ]]' - "$tmp/clip"
[[ -s $tmp/clip/dictation ]] && tr '\n' ' ' <"$tmp/clip/dictation" && echo
desc="5 the proxy and any other place saw nothing"
check bash -c '[[ -s $1 ]] && ! grep -qE "\"at\": \"(proxy|elsewhere)\"" "$1"' - "$tmp/seen"
desc="6 nothing that was selected or said is in the shell's log"
check bash -c '! grep -E "land around|hunter2|What is a lake" "$1"' - "$tmp/out"

# voice.sh against stand-ins of the tools, one folder each and nothing else in reach, the owner's own tool least of all: what they are told.
tool() { # NAME LINE...: a program that says how it was called, then runs LINE
  printf '#!/bin/sh\necho "%s $*" >>"$GF_CALLS"\n%s\n' "$(basename "$1")" "${2:-:}" >"$tmp/$1"
  chmod +x "$tmp/$1"
}
said() { # FOLDER ORDER: what was called, on one line
  : >"$tmp/calls"
  GF_CALLS="$tmp/calls" PATH="$tmp/$1" /bin/sh shell/jose/voice.sh "$2" >"$tmp/written" 2>/dev/null || true
  tr '\n' ',' <"$tmp/calls"
}
mkdir -p "$tmp"/{plain,old,hex,other}
tool plain/voxtype
tool old/voxtype '[ "$2" != cancel ]'
for t in hex other; do
  tool $t/omarchy-dictation
  printf '#!/bin/sh\necho %s\n' "$t" >"$tmp/$t/omarchy-default-dictation"
  chmod +x "$tmp/$t/omarchy-default-dictation"
  tool $t/$t 'echo "the words"'
done
desc="7 without its field, Voxtype and Hex are told to write nothing, and the words of Hex go nowhere"
check test "$(said plain cancel)" = "voxtype record cancel,"
check test "$(said hex cancel)$(cat "$tmp/written")" = "hex dictation stop --print,"
desc="8 a tool that has no such order, or refuses it, closes its microphone all the same"
check test "$(said old cancel)" = "voxtype record cancel,voxtype record stop,"
check test "$(said other cancel)" = "omarchy-dictation stop,"
desc="9 start and stop go to the one chosen in Omarchy, else to Voxtype"
check test "$(said plain start)$(said plain stop)$(said hex start)$(said other stop)" = "voxtype record start,voxtype record stop,omarchy-dictation start,omarchy-dictation stop,"
exit $fail
