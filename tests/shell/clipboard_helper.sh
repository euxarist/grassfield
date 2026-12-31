#!/bin/bash
# grassfield-clipboard-helper (ADR-0034) as a process, against tests/fixtures/fake-clipboard-server: never the owner's clipboard or
# session. Every helper runs under `env -i` with a mktemp -d runtime directory, and is given the fake server's socket as --display
# (a path inside that directory, checked here). Prints PASS or FAIL lines; exits 1 on any FAIL; SKIPs where Unix sockets cannot be
# created (a sandbox). Builds the helper and the fake server with apps/clipboard-helper/build-direct.sh.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
build=$root/.dev/build
helper=${GRASSFIELD_CLIPBOARD_HELPER_TEST_BIN:-$build/grassfield-clipboard-helper}
server=$build/fake-clipboard-server
"$root/apps/clipboard-helper/build-direct.sh" >/dev/null 2>&1 || { echo "FAIL clipboard_helper: the helper does not build"; exit 1; }
"$root/apps/clipboard-helper/build-direct.sh" --fake-server >/dev/null 2>&1 || { echo "FAIL clipboard_helper: the fake server does not build"; exit 1; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/gf-clip.XXXXXX")
if ! python3 -I -c 'import socket,sys; socket.socket(socket.AF_UNIX).bind(sys.argv[1])' "$tmp/probe" 2>/dev/null; then
  echo "SKIP clipboard_helper: Unix sockets cannot be created here"
  rm -rf "$tmp"
  exit 0
fi
rm -f "$tmp/probe"
umask 022 # the helper must make its files 0600 whatever umask it inherits
fail=0
pids=()
cleanup() {
  local p
  for p in "${pids[@]}"; do kill "$p" 2>/dev/null; done
  wait 2>/dev/null
  rm -rf "$tmp"
}
trap cleanup EXIT

pass() { echo "PASS clipboard_helper: $1"; }
bad() { echo "FAIL clipboard_helper: $1"; fail=1; }
check() { # <what> <want> <got>
  if [[ $2 == "$3" ]]; then pass "$1"; else bad "$1: wanted [$2], got [$3]"; fi
}
US=$'\037'

# start_server <name> [args...]: fd for commands in srv_<name>, output in $tmp/<name>.out
start_server() {
  local name=$1
  shift
  mkfifo "$tmp/$name.in"
  env -i PATH=/usr/bin:/bin "$server" --socket "$tmp/$name.sock" "$@" <"$tmp/$name.in" >"$tmp/$name.out" 2>"$tmp/$name.err" &
  pids+=($!)
  exec {fd}>"$tmp/$name.in"
  printf -v "srv_$name" '%s' "$fd"
  waitline "$tmp/$name.out" '^READY$' 5 >/dev/null
}
srv() { # <name> <command line>
  local v="srv_$1"
  printf '%s\n' "$2" >&"${!v}"
}
# start_helper <name> <display socket> [args...]: commands through hlp_<name>, output $tmp/<name>.out, log $tmp/<name>.err
start_helper() {
  local name=$1 display=$2
  shift 2
  mkfifo "$tmp/$name.in"
  env -i PATH=/usr/bin:/bin "$helper" --display "$display" --state "$tmp/state" --runtime "$tmp/run/clipboard" "$@" \
    <"$tmp/$name.in" >"$tmp/$name.out" 2>"$tmp/$name.err" &
  pids+=($!)
  printf -v "pid_$name" '%s' "$!"
  exec {fd}>"$tmp/$name.in"
  printf -v "hlp_$name" '%s' "$fd"
}
hlp() { # <name> <field>...: one line, fields joined by US
  local v="hlp_$1"
  shift
  local IFS=$US
  printf '%s\n' "$*" >&"${!v}"
}
stop_helper() { # QUIT, then the helper must end by itself with exit 0 (never a crash, whatever is running)
  local v="hlp_$1" p="pid_$1" rc
  hlp "$1" QUIT
  local f=${!v}
  exec {f}>&-
  wait "${!p}" 2>/dev/null
  rc=$?
  check "helper $1 ends on QUIT with exit 0" 0 "$rc"
}
# waitline <file> <regex> <seconds>: prints the first matching line (US shown as |), returns 1 when none came
waitline() {
  local file=$1 re=$2 limit=$3 i line
  for ((i = 0; i < limit * 50; i++)); do
    line=$(tr "$US" '|' <"$file" 2>/dev/null | grep -a -m1 -E -- "$re") && { echo "$line"; return 0; }
    sleep 0.02
  done
  return 1
}
count() { tr "$US" '|' <"$1" 2>/dev/null | grep -a -c -E -- "$2"; }
field() { # <line with |> <n>
  awk -F'|' -v n="$2" '{ print $n }' <<<"$1"
}
hex() { printf '%s' "$1" | od -v -An -tx1 | tr -d ' \n'; }

# answers the next offer of helper <name> with Y; prints the item line
approve() { # <helper> <offers seen before> <app>
  local name=$1 before=$2 o seq
  o=$(waitline_nth "$tmp/$name.out" '^O\|' $((before + 1)) 5) || return 1
  seq=$(field "$o" 2)
  hlp "$name" Y "$seq" "$3"
}
waitline_nth() { # <file> <regex> <n> <seconds>: the n-th matching line
  local file=$1 re=$2 n=$3 limit=$4 i line
  for ((i = 0; i < limit * 50; i++)); do
    line=$(tr "$US" '|' <"$file" 2>/dev/null | grep -a -E -- "$re" | sed -n "${n}p")
    [[ -n $line ]] && { echo "$line"; return 0; }
    sleep 0.02
  done
  return 1
}
mode() { stat -c '%a' "$1" 2>/dev/null; }

# --- 1. The display: only --display, an absolute path to this user's socket ---------------------------------------------------
start_server main
start_server decoy
env -i PATH=/usr/bin "$helper" --state "$tmp/state" --runtime "$tmp/run/clipboard" </dev/null >/dev/null 2>&1
check "refused without --display (no default display)" 2 $?
env -i PATH=/usr/bin "$helper" --display main.sock --state "$tmp/state" --runtime "$tmp/run/clipboard" </dev/null >/dev/null 2>&1
check "refused with a relative display" 2 $?
: >"$tmp/not-a-socket"
out=$(env -i PATH=/usr/bin "$helper" --display "$tmp/not-a-socket" --state "$tmp/state" --runtime "$tmp/run/clipboard" </dev/null 2>/dev/null)
rc=$?
check "refused with a path that is not a socket" "1 S|error" "$rc $(tr "$US" '|' <<<"$out" | cut -d'|' -f1-2)"
# A decoy WAYLAND_SOCKET (a descriptor connected to a second server) and a decoy WAYLAND_DISPLAY: the helper must use neither.
mkfifo "$tmp/decoyhelper.in"
python3 -I -c '
import os, socket, sys
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.connect(sys.argv[1])
fd = s.detach()
os.set_inheritable(fd, True)
env = {"PATH": "/usr/bin:/bin", "WAYLAND_SOCKET": str(fd), "WAYLAND_DISPLAY": sys.argv[1]}
os.execve(sys.argv[2], [sys.argv[2]] + sys.argv[3:], env)' "$tmp/decoy.sock" "$helper" --display "$tmp/main.sock" --state "$tmp/state" \
  --runtime "$tmp/run/clipboard" <"$tmp/decoyhelper.in" >"$tmp/decoyhelper.out" 2>"$tmp/decoyhelper.err" &
decoy_pid=$!
pids+=("$decoy_pid")
exec {decoy_fd}>"$tmp/decoyhelper.in"
waitline "$tmp/decoyhelper.out" '^S\|ok' 5 >/dev/null
check "the helper talked to the --display server" 1 "$(count "$tmp/main.out" '^BIND data-control$')"
sleep 0.3
check "the decoy WAYLAND_SOCKET server was never used (no global bound)" 0 "$(count "$tmp/decoy.out" '^BIND')"
case "$tmp/main.sock" in "$tmp"/*) pass "the --display socket lies in the test's own directory" ;; *) bad "socket outside the test directory" ;; esac
printf 'QUIT\n' >&"$decoy_fd"
exec {decoy_fd}>&-
wait "$decoy_pid" 2>/dev/null

# --- 2. Paused until the shell resumes; the first selection after a (re)start is never recorded --------------------------------
srv main "SELECT text/plain;charset=utf-8|hex:$(hex 'before the start')"
start_helper a "$tmp/main.sock" --retention 600000
waitline "$tmp/a.out" '^S\|ok' 5 >/dev/null || bad "the helper did not start"
check "no core file of what was copied (ADR-0101)" "0 0" "$(awk '/^Max core file size/ { print $5, $6 }' "/proc/$pid_a/limits" 2>/dev/null)"
# Nor its memory for the person's other programs (PR_SET_DUMPABLE): the kernel then refuses what it lets them read of this shell. Root reads all.
if ((EUID != 0)); then
  readable() { if head -c 1 "/proc/$1/environ" >/dev/null 2>&1; then echo read; else echo refused; fi; }
  check "nor its memory read by the person's other programs" "read refused root" \
    "$(readable $$) $(readable "$pid_a") $(stat -c %U "/proc/$pid_a/environ" 2>/dev/null)"
else
  echo "SKIP clipboard_helper: its memory closed to the person's other programs: this test runs as root"
fi
check "lock state reported at start" "L|0" "$(waitline "$tmp/a.out" '^L\|' 2)"
sleep 0.3
check "no data-control device before the shell resumes" 0 "$(count "$tmp/main.out" '^DEVICE$')"
hlp a R
waitline_nth "$tmp/main.out" '^DEVICE$' 1 5 >/dev/null || bad "no device after resume"
sleep 0.3
check "the selection present at the start is not offered" 0 "$(count "$tmp/a.out" '^O\|')"
check "...and its data never requested" 0 "$(count "$tmp/main.out" '^RECEIVE')"

# --- 3. A copy: offered, read only after Y, recorded with its formatted part ----------------------------------------------------
canary="canary-$RANDOM-$RANDOM-text"
srv main "SELECT text/plain;charset=utf-8|hex:$(hex "Hello $canary") text/html|hex:$(hex "<b>Hello $canary</b>")"
o=$(waitline "$tmp/a.out" '^O\|' 5) || bad "no offer"
check "the offer says its kind" text "$(field "$o" 3)"
sleep 0.3
check "nothing read before the shell's answer" 0 "$(count "$tmp/main.out" '^RECEIVE')"
hlp a Y "$(field "$o" 2)" org.example.Editor
item=$(waitline "$tmp/a.out" '^I\|' 5) || bad "no item"
text_id=$(field "$item" 2)
check "the item's title" "Hello $canary" "$(field "$item" 10)"
check "the item keeps its HTML (formatted)" "1 text/plain,text/html" "$(field "$item" 8) $(field "$item" 4)"
check "the item's source app" org.example.Editor "$(field "$item" 13)"

# --- 4. N: the copy is never read -------------------------------------------------------------------------------------------
before=$(count "$tmp/main.out" '^RECEIVE')
srv main "SELECT text/plain;charset=utf-8|hex:$(hex 'refused by the shell')"
o=$(waitline_nth "$tmp/a.out" '^O\|' 2 5) || bad "no second offer"
hlp a N "$(field "$o" 2)"
sleep 0.4
check "N: no data requested" "$before" "$(count "$tmp/main.out" '^RECEIVE')"
check "N: no item" 1 "$(count "$tmp/a.out" '^I\|')"

# --- 5. Password-manager hints: no offer, no data requested -------------------------------------------------------------------
for hint in x-kde-passwordManagerHint org.nspasteboard.ConcealedType org.nspasteboard.TransientType; do
  srv main "SELECT text/plain;charset=utf-8|hex:$(hex hunter2) $hint|hex:$(hex secret)"
  sleep 0.3
done
check "hinted copies: no offer to the shell" 2 "$(count "$tmp/a.out" '^O\|')"
check "hinted copies: their data never requested" "$before" "$(count "$tmp/main.out" '^RECEIVE')"
grep -a -q 'password-manager hint' "$tmp/a.err" && pass "hinted copies logged by reason" || bad "no log line for the hint"

# --- 6. Never truncated: a copy over its cap, or one whose source never answers, is not recorded --------------------------------
srv main "SELECT text/plain;charset=utf-8|big:300000"
approve a 2 x >/dev/null
sleep 0.6 # the read ends (over its cap) before the next copy replaces it
srv main "SELECT text/plain;charset=utf-8|hang"
sleep 0.4
approve a 3 x >/dev/null
sleep 2.6
check "over the cap and late copies: no item" 1 "$(count "$tmp/a.out" '^I\|')"
grep -a -q 'over its limit' "$tmp/a.err" && pass "over the cap logged" || bad "no over-cap log"
srv main "SELECT text/plain;charset=utf-8|hex:$(hex 'after the hang')"
approve a 4 x >/dev/null
waitline "$tmp/a.out" '^I\|[0-9a-f]+\|text\|.*\|after the hang\|' 5 >/dev/null && pass "capture goes on after a source that hangs" || bad "capture stuck after a hang"

# --- 7. Images: the worker decodes only the format given ------------------------------------------------------------------------
python3 -I -c '
import struct, sys, zlib
w, h = 600, 300
raw = b"".join(b"\x00" + bytes([200, 30, 30]) * w for _ in range(h))
def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
open(sys.argv[1], "wb").write(png)' "$tmp/red.png"
srv main "SELECT image/png|file:$tmp/red.png text/html|hex:$(hex '<img src=x>')"
approve a 5 org.example.Viewer >/dev/null
img=$(waitline "$tmp/a.out" '^I\|[0-9a-f]+\|image\|' 5) || bad "no image item"
thumb=$(field "$img" 12)
img_id=$(field "$img" 2)
[[ -f $thumb ]] && pass "the image has a thumbnail" || bad "no thumbnail file"
check "the thumbnail is 0600" 600 "$(mode "$thumb")"
check "the image says its own size" 600x300 "$(field "$img" 14)"
python3 -I -c 'import struct,sys; d=open(sys.argv[1],"rb").read(); print(*struct.unpack(">II", d[16:24]))' "$thumb" >"$tmp/dims" 2>/dev/null
check "the thumbnail is at most 256 px" "256 128" "$(cat "$tmp/dims")"
printf '%%PDF-1.7\n1 0 obj\n<< >>\nendobj\n' >"$tmp/fake.png"
srv main "SELECT image/png|file:$tmp/fake.png"
approve a 6 x >/dev/null
sleep 2.5
check "a PDF offered as PNG is not recorded" 1 "$(count "$tmp/a.out" '^I\|[0-9a-f]+\|image\|')"
# SVG and TIFF bytes behind a PNG offer: the worker reads PNG only (no other image plugin is reached), nothing is recorded.
printf '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64"><rect width="64" height="64"/></svg>' >"$tmp/fake.svg"
printf 'II*\000\010\000\000\000\000\000' >"$tmp/fake.tiff"
for f in svg tiff; do
  offers=$(count "$tmp/a.out" '^O\|')
  srv main "SELECT image/png|file:$tmp/fake.$f"
  approve a "$offers" x >/dev/null
  sleep 1
done
check "SVG and TIFF offered as PNG are not recorded" 1 "$(count "$tmp/a.out" '^I\|[0-9a-f]+\|image\|')"
offers=$(count "$tmp/a.out" '^O\|')
srv main "SELECT image/gif|hex:47494638"
sleep 0.3
check "GIF is not offered" "$offers" "$(count "$tmp/a.out" '^O\|')"

# --- 8. Locks: the compositor's lock (any locker), the shell's pause --------------------------------------------------------
# A lock while an approved copy is being read: the read is dropped at once, and the copy is not recorded although its source
# answers in full 0.8 s after the request (a read that ran on would end well within its 2 s deadline).
items=$(count "$tmp/a.out" '^I\|')
offers=$(count "$tmp/a.out" '^O\|')
receives=$(count "$tmp/main.out" '^RECEIVE')
srv main "SELECT text/plain;charset=utf-8|slow:800:hex:$(hex 'read across a lock')"
approve a "$offers" x >/dev/null
waitline_nth "$tmp/main.out" '^RECEIVE' $((receives + 1)) 3 >/dev/null || bad "the slow copy was not read"
srv main LOCK
check "the compositor's lock is reported" "L|1" "$(waitline "$tmp/a.out" '^L\|1' 3)"
waitline "$tmp/main.out" '^DEVICE_GONE$' 3 >/dev/null && pass "no device while locked" || bad "device kept while locked"
sleep 1.2
check "a lock during a read: the copy is not recorded" "$items" "$(count "$tmp/a.out" '^I\|')"
before_o=$(count "$tmp/a.out" '^O\|')
before_r=$(count "$tmp/main.out" '^RECEIVE')
srv main "SELECT text/plain;charset=utf-8|hex:$(hex 'copied under the lock')"
sleep 0.4
check "a copy under the lock: no offer" "$before_o" "$(count "$tmp/a.out" '^O\|')"
check "a copy under the lock: no data requested" "$before_r" "$(count "$tmp/main.out" '^RECEIVE')"
# A second helper started while the session is locked: paused from its first event.
start_helper b "$tmp/main.sock"
waitline "$tmp/b.out" '^S\|ok' 5 >/dev/null
check "a helper started under a lock knows it at once" "L|1" "$(waitline "$tmp/b.out" '^L\|' 2)"
hlp b R
sleep 0.4
devices=$(count "$tmp/main.out" '^DEVICE$')
stop_helper b
srv main UNLOCK
waitline "$tmp/a.out" '^L\|0' 3 >/dev/null || bad "no unlock reported"
waitline_nth "$tmp/main.out" '^DEVICE$' $((devices + 1)) 3 >/dev/null && pass "a device again after the unlock" || bad "no device after unlock"
sleep 0.4
check "the selection copied under the lock is skipped after the unlock" "$before_o" "$(count "$tmp/a.out" '^O\|')"
gone=$(count "$tmp/main.out" '^DEVICE_GONE$')
hlp a P
waitline_nth "$tmp/main.out" '^DEVICE_GONE$' $((gone + 1)) 3 >/dev/null && pass "the shell's pause removes the device" || bad "pause kept the device"
srv main "SELECT text/plain;charset=utf-8|hex:$(hex 'copied while paused')"
sleep 0.3
check "paused: no offer" "$before_o" "$(count "$tmp/a.out" '^O\|')"
hlp a R
sleep 0.3

# --- 9. Serving an item back: every type, the marker, plain only -------------------------------------------------------------
hlp a C "$text_id" 0
waitline "$tmp/a.out" "^A\|$text_id" 3 >/dev/null && pass "the clipboard holds the item (A)" || bad "no A after C"
sel=$(waitline "$tmp/main.out" '^SELECTION .*application/x-grassfield-clipboard-item' 3)
[[ $sel == *text/html* && $sel == *UTF8_STRING* ]] && pass "served with its plain types, its HTML and the marker" || bad "served types: $sel"
srv main "PASTE text/plain;charset=utf-8 $tmp/pasted.txt"
waitline "$tmp/main.out" '^PASTED text/plain;charset=utf-8' 5 >/dev/null
check "pasted text" "Hello $canary" "$(cat "$tmp/pasted.txt")"
# Its own selection comes back as an update of the same item (moved to the top), never as a new one.
check "its own selection is not recorded again" 1 "$(tr "$US" '|' <"$tmp/a.out" | awk -F'|' -v t="Hello $canary" '$1 == "I" && $10 == t { print $2 }' | sort -u | wc -l)"
hlp a C "$text_id" 1
sleep 0.4
last=$(grep -a '^SELECTION' "$tmp/main.out" | tail -1)
[[ $last != *text/html* ]] && pass "Paste as Plain Text offers no HTML" || bad "plain only still offers HTML: $last"
# Paste As › (CB-16): each form is served as plain text under the item's marker; the history keeps the item as it is.
paste_as() { # <id> <form>: the text the clipboard then gives
  local acks pastes
  acks=$(count "$tmp/a.out" "^A\\|$1")
  pastes=$(count "$tmp/main.out" '^PASTED')
  hlp a C "$1" "$2"
  waitline_nth "$tmp/a.out" "^A\\|$1" $((acks + 1)) 3 >/dev/null || { echo "(no A)"; return; }
  rm -f "$tmp/as.txt"
  srv main "PASTE text/plain;charset=utf-8 $tmp/as.txt"
  waitline_nth "$tmp/main.out" '^PASTED' $((pastes + 1)) 5 >/dev/null
  cat "$tmp/as.txt"
}
ids() { tr "$US" '|' <"$tmp/a.out" | awk -F'|' '$1 == "I" { print $2 }' | sort -u | wc -l; }
known=$(ids)
check "Paste As Upper Case" "HELLO ${canary^^}" "$(paste_as "$text_id" upper)"
check "Paste As Markdown, from the HTML part" "**Hello $canary**" "$(paste_as "$text_id" markdown)"
last=$(grep -a '^SELECTION' "$tmp/main.out" | tail -1)
[[ $last != *text/html* && $last == *application/x-grassfield-clipboard-item* ]] && pass "a form is offered as plain text, with the marker" || bad "a form's types: $last"
check "the history keeps the item, and no form of it" "$known" "$(ids)"
check "the item is served as it was afterwards" "Hello $canary" "$(paste_as "$text_id" 0)"
refused=$(count "$tmp/a.out" '^A(\||$)')
hlp a C "$text_id" json
waitline "$tmp/a.out" "^N\\|not-json\\|$text_id" 3 >/dev/null && pass "Paste As Indented JSON says when a text is not JSON" || bad "no not-json notice"
check "...after refusing the copy" "$((refused + 1)) A" "$(count "$tmp/a.out" '^A(\||$)') $(tr "$US" '|' <"$tmp/a.out" | grep -a '^A' | tail -1 | tr -d '|')"
# A reader that stops reading never holds a writer: 200,000 bytes fill the pipe, and the helper closes its end after 2 s.
offers=$(count "$tmp/a.out" '^O\|')
srv main "SELECT text/plain;charset=utf-8|big:200000"
approve a "$offers" x >/dev/null
big=$(waitline "$tmp/a.out" '^I\|[0-9a-f]+\|text\|.*\|a{200}\|' 5) || bad "no 200,000-byte item"
big_id=$(field "$big" 2)
hlp a C "$big_id" 1
waitline "$tmp/a.out" "^A\\|$big_id" 3 >/dev/null || bad "the large item is not on the clipboard"
srv main "STALL text/plain;charset=utf-8"
closed=$(waitline "$tmp/main.out" '^STALL_' 8)
ms=${closed#STALL_CLOSED }
if [[ $closed == STALL_CLOSED* ]] && ((ms >= 1500 && ms <= 4000)); then
  pass "a writer whose reader stops reading is closed after 2 s ($ms ms)"
else
  bad "stalled writer: [$closed]"
fi
# A reader that keeps reading, however slowly, gets the whole answer: the 2 s limit counts time without progress, not the total.
# 8 KiB every 250 ms: the helper is still writing about 4 s after the request (the pipe holds 64 KiB of the 200,000 bytes).
start_ms=$(date +%s%3N)
srv main "PASTE text/plain;charset=utf-8 $tmp/slow.txt 8192 250"
waitline "$tmp/main.out" '^PASTED text/plain;charset=utf-8 200000$' 15 >/dev/null
took=$(($(date +%s%3N) - start_ms))
check "a slow reader that keeps reading gets all 200,000 bytes" 200000 "$(stat -c %s "$tmp/slow.txt" 2>/dev/null)"
if ((took > 4000)); then pass "...with the helper writing well past 2 s ($took ms in all)"; else bad "the slow paste took $took ms: the case needs the writes to last past 2 s"; fi

# --- 10. Search, pins, stores, clearing ------------------------------------------------------------------------------------
hlp a Q 7 "hello"
check "search finds the text" "R|7|$text_id" "$(waitline "$tmp/a.out" '^R\|7' 3)"
hlp a PIN "$text_id"
waitline "$tmp/a.out" "^I\\|$text_id\\|text\\|[^|]*\\|[0-9]+\\|[0-9]+\\|[1-9]" 3 >/dev/null && pass "pinned" || bad "pin not reported"
check "the pinned store directory is 0700" 700 "$(mode "$tmp/state/pinned")"
check "the pinned index is 0600" 600 "$(mode "$tmp/state/pinned/index.json")"
check "the pinned item file is 0600" 600 "$(mode "$tmp/state/pinned/$text_id.item")"
[[ ! -e $tmp/state/history ]] && pass "no history store without the opt-in" || bad "history written without the opt-in"
hlp a CH
sleep 0.3
check "Clear History spares the pin" 0 "$(count "$tmp/a.out" "^X\\|$text_id")"
grep -a -q "^X${US}$img_id" "$tmp/a.out" && pass "Clear History removes the rest" || bad "image not cleared"
[[ ! -e $thumb ]] && pass "the cleared image's thumbnail is gone" || bad "thumbnail left"
stop_helper a
[[ ! -e $tmp/run/clipboard ]] && pass "the runtime directory is removed at exit" || bad "runtime directory left"
# A pinned image that the worker cannot turn into a thumbnail (here: bytes that are no PNG) is kept, shown without a thumbnail:
# a worker's failure (late under load, failed to start) never deletes what the user kept.
bad_id=00000000000badd0
python3 -I - "$tmp/state/pinned" "$bad_id" <<'PY'
import json, os, sys
d, iid = sys.argv[1], sys.argv[2]
data = b"\x89PNG\r\n\x1a\n" + b"no image here" * 8
fd = os.open(os.path.join(d, iid + ".item"), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
os.write(fd, b"GFCLIP1\n1\nimage/png\n" + str(len(data)).encode() + b"\n" + data)
os.close(fd)
path = os.path.join(d, "index.json")
index = json.load(open(path))
index["items"].append({"id": iid, "kind": "image", "mimes": ["image/png"], "size": len(data), "copiedAt": 1, "bootId": "",
                       "bootAt": 0, "pinnedAt": 2, "title": "", "app": ""})
fd = os.open(path, os.O_WRONLY | os.O_TRUNC)
os.write(fd, json.dumps(index).encode())
os.close(fd)
PY
start_helper c "$tmp/main.sock" --history-store 1
waitline "$tmp/c.out" "^I\\|$text_id\\|" 5 >/dev/null && pass "the pin survives a restart" || bad "pin lost at restart"
kept=$(waitline "$tmp/c.out" "^I\\|$bad_id\\|image\\|" 5) || bad "the pinned image whose worker failed is not shown"
check "a pinned image whose worker fails is kept, without a thumbnail" "" "$(field "$kept" 12)"
sleep 0.5
check "...and never removed" "0 yes" "$(count "$tmp/c.out" "^X\\|$bad_id") $([[ -f $tmp/state/pinned/$bad_id.item ]] && echo yes || echo no)"
grep -a -q "thumbnail failed: the item is kept" "$tmp/c.err" && pass "the failed thumbnail is logged by reason" || bad "no log for the failed thumbnail"
hlp c R
sleep 0.3
srv main "SELECT text/plain;charset=utf-8|hex:$(hex 'kept on disk')"
approve c 0 x >/dev/null
waitline "$tmp/c.out" '^I\|[0-9a-f]+\|text\|.*\|kept on disk\|' 3 >/dev/null
for ((i = 0; i < 100; i++)); do # the history's index is written once per change, a moment after it: longer on a busy disk
  [[ -e $tmp/state/history/index.json ]] && break
  sleep 0.05
done
check "the opt-in history store is 0600" 600 "$(mode "$tmp/state/history/index.json")"
stop_helper c
# The one-shot clears the shell runs while the history is off: each deletes its own store only.
cp -a "$tmp/state" "$tmp/state2"
env -i PATH=/usr/bin:/bin "$helper" --clear-pinned --state "$tmp/state2" </dev/null >/dev/null 2>&1
check "--clear-pinned: exit 0, the pinned store gone, the history store kept" "0 no yes" \
  "$? $([[ -e $tmp/state2/pinned ]] && echo yes || echo no) $([[ -e $tmp/state2/history/index.json ]] && echo yes || echo no)"
env -i PATH=/usr/bin:/bin "$helper" --clear-history --state "$tmp/state2" </dev/null >/dev/null 2>&1
check "--clear-history: exit 0, the history store gone" "0 no" "$? $([[ -e $tmp/state2/history ]] && echo yes || echo no)"
# Expiry at load: an item older than the retention, and one from another boot dated in the future, are deleted before anything
# is shown (memory and disk).
cp -a "$tmp/state" "$tmp/state3"
cp -a "$tmp/state" "$tmp/state4"
python3 -I - "$tmp/state4/history/index.json" <<'PY'
import json, os, sys, time
path = sys.argv[1]
index = json.load(open(path))
for it in index["items"]:
    it["copiedAt"] = time.time() * 1000 + 86400000
    it["bootId"] = "another-boot"
fd = os.open(path, os.O_WRONLY | os.O_TRUNC)
os.write(fd, json.dumps(index).encode())
os.close(fd)
PY
sleep 1.1
env -i PATH=/usr/bin:/bin "$helper" --display "$tmp/main.sock" --state "$tmp/state3" --runtime "$tmp/run/clipboard" \
  --retention 1000 --history-store 1 </dev/null >"$tmp/expired.out" 2>/dev/null
check "expiry at load: an item past the retention is never shown and its store is deleted (exit 0 at once)" "0 0 no" \
  "$? $(count "$tmp/expired.out" '^I\|[0-9a-f]+\|text\|.*\|kept on disk\|') $([[ -e $tmp/state3/history ]] && echo yes || echo no)"
env -i PATH=/usr/bin:/bin "$helper" --display "$tmp/main.sock" --state "$tmp/state4" --runtime "$tmp/run/clipboard" \
  --history-store 1 </dev/null >"$tmp/future.out" 2>/dev/null
check "expiry at load: an item of another boot dated in the future is deleted (exit 0 at once)" "0 0 no" \
  "$? $(count "$tmp/future.out" '^I\|[0-9a-f]+\|text\|.*\|kept on disk\|') $([[ -e $tmp/state4/history ]] && echo yes || echo no)"
start_helper d "$tmp/main.sock" --history-store 1
waitline "$tmp/d.out" '^I\|[0-9a-f]+\|text\|.*\|kept on disk\|' 5 >/dev/null && pass "the history store is read back" || bad "history store not read"
hlp d D 0
sleep 0.3
[[ ! -e $tmp/state/history ]] && pass "switching the store off deletes it" || bad "history store left after D 0"
hlp d T 1000
sleep 1.3
hlp d E
waitline "$tmp/d.out" '^X\|' 3 >/dev/null && pass "retention removes old items" || bad "nothing expired"
check "retention spares the pin" 0 "$(count "$tmp/d.out" "^X\\|$text_id")"
hlp d CP
waitline "$tmp/d.out" "^X\\|$text_id" 3 >/dev/null && pass "clearing the pins removes them" || bad "pins not cleared"
sleep 0.2
[[ ! -e $tmp/state/pinned ]] && pass "the pinned store is deleted with them" || bad "pinned store left"
stop_helper d

# --- 10b. A new copy's image goes before the stored thumbnails -----------------------------------------------------------------
# 16 pinned images of 3,000 x 3,000 px wait for their thumbnails at start; an image copied once the helper runs goes before
# those still waiting (it used to wait behind all of them).
python3 -I - "$tmp/state5/pinned" <<'PY'
import json, os, struct, sys, zlib
d = sys.argv[1]
os.makedirs(d, mode=0o700)
def chunk(t, data):
    return struct.pack(">I", len(data)) + t + data + struct.pack(">I", zlib.crc32(t + data) & 0xffffffff)
w = h = 3000
head = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
head += chunk(b"IDAT", zlib.compress((b"\x00" + bytes([30, 120, 200]) * w) * h, 1))
items = []
for n in range(16):
    iid = "%016x" % (0xa000 + n)
    png = head + chunk(b"tEXt", b"n\x00" + str(n).encode()) + chunk(b"IEND", b"")
    fd = os.open(os.path.join(d, iid + ".item"), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    os.write(fd, b"GFCLIP1\n1\nimage/png\n" + str(len(png)).encode() + b"\n" + png)
    os.close(fd)
    items.append({"id": iid, "kind": "image", "mimes": ["image/png"], "size": len(png), "copiedAt": 1, "bootId": "", "bootAt": 0,
                  "pinnedAt": 100 + n, "title": "", "app": ""})
fd = os.open(os.path.join(d, "index.json"), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
os.write(fd, json.dumps({"version": 1, "items": items}).encode())
os.close(fd)
PY
devices=$(count "$tmp/main.out" '^DEVICE$')
start_helper g "$tmp/main.sock" --state "$tmp/state5"
waitline "$tmp/g.out" '^S\|ok' 5 >/dev/null || bad "helper g did not start"
hlp g R
waitline_nth "$tmp/main.out" '^DEVICE$' $((devices + 1)) 3 >/dev/null || bad "helper g has no device"
sleep 0.2
offers=$(count "$tmp/g.out" '^O\|')
srv main "SELECT image/png|file:$tmp/red.png"
approve g "$offers" org.example.New >/dev/null
waitline "$tmp/g.out" '^I\|[0-9a-f]+\|image\|.*\|org\.example\.New\|' 15 >/dev/null || bad "the new image was not recorded"
# Where it waited, from the helper's own count (no timing): never behind a stored thumbnail. On a machine fast enough to finish
# the 16 before the copy arrives, nothing was left to jump: the case is reported as not exercised, never as a failure.
queued=$(grep -a -m1 'a new image waits for the worker' "$tmp/g.err")
if [[ $queued =~ ([0-9]+)\ stored\ ahead,\ ([0-9]+)\ stored\ behind ]]; then
  if ((BASH_REMATCH[2] == 0)); then
    echo "SKIP clipboard_helper: new image before stored thumbnails not exercised (all 16 were done before the copy)"
  else
    check "a new image goes before the stored thumbnails still waiting (${BASH_REMATCH[2]} behind it)" 0 "${BASH_REMATCH[1]}"
  fi
else
  bad "no queue line for the new image: [$queued]"
fi
stop_helper g

# --- 10c. Clears asked while no helper ran (review of f7cd664) ----------------------------------------------------------------
# Settings writes search.clipboard.clearedAt and .pinnedClearedAt whether a helper runs or not; the shell passes them at start
# (--cleared-at, --pinned-cleared-at) or, with the history off, runs --apply-clears. The helper records what it carried out in
# <state>/clears and carries out at start, before anything is loaded or shown, any value it has not.
s6=$tmp/state6
copy_in() { # <helper> <offers seen before> <text>: copies <text>, approves it, prints its id
  srv main "SELECT text/plain;charset=utf-8|hex:$(hex "$3")"
  approve "$1" "$2" x >/dev/null
  field "$(waitline "$tmp/$1.out" "^I\\|[0-9a-f]+\\|text\\|.*\\|$3\\|" 3)" 2
}
start_helper k "$tmp/main.sock" --state "$s6" --history-store 1 --cleared-at 0 --pinned-cleared-at 0
waitline "$tmp/k.out" '^S\|ok' 5 >/dev/null || bad "helper k did not start"
hlp k R
sleep 0.3
copy_in k 0 'cleared while stopped' >/dev/null
pin6=$(copy_in k 1 'pinned before')
hlp k PIN "$pin6"
waitline "$tmp/k.out" "^I\\|$pin6\\|text\\|[^|]*\\|[0-9]+\\|[0-9]+\\|[1-9]" 3 >/dev/null || bad "the pin was not reported"
stop_helper k
check "the clears record: 0600, the values carried out" "600 GFCLEARS1 0 0" "$(mode "$s6/clears") $(cat "$s6/clears" 2>/dev/null)"
# Clear Clipboard History written while no helper ran: the next start never shows the history; the pin stays.
start_helper m "$tmp/main.sock" --state "$s6" --history-store 1 --cleared-at 5000 --pinned-cleared-at 0
waitline "$tmp/m.out" "^I\\|$pin6\\|" 5 >/dev/null && pass "a history clear asked while stopped spares the pin" || bad "the pin is gone"
waitline "$tmp/m.out" '^S\|ok' 5 >/dev/null || bad "helper m did not start"
check "a history clear asked while stopped: the history is never shown" 0 "$(count "$tmp/m.out" '\|cleared while stopped\|')"
check "...the record says it was carried out" "GFCLEARS1 5000 0" "$(cat "$s6/clears" 2>/dev/null)"
grep -a -q "a clear asked while no helper ran was carried out (the history store)" "$tmp/m.err" && pass "...logged by reason" || bad "the clear at start is not logged"
stop_helper m
# Also delete pinned items, written while the history is off (the shell runs --apply-clears).
env -i PATH=/usr/bin:/bin "$helper" --apply-clears --state "$s6" --cleared-at 5000 --pinned-cleared-at 6000 </dev/null >/dev/null 2>&1
check "--apply-clears: exit 0, the pins gone, the record updated" "0 no GFCLEARS1 5000 6000" \
  "$? $([[ -e $s6/pinned ]] && echo yes || echo no) $(cat "$s6/clears" 2>/dev/null)"
env -i PATH=/usr/bin:/bin "$helper" --apply-clears --state "$s6" --cleared-at 5x00 </dev/null >/dev/null 2>&1
check "--apply-clears refuses a time that is not digits" 2 "$?"
# The same values again (the shell restarting): nothing is cleared again.
start_helper n "$tmp/main.sock" --state "$s6" --history-store 1 --cleared-at 5000 --pinned-cleared-at 6000
waitline "$tmp/n.out" '^S\|ok' 5 >/dev/null || bad "helper n did not start"
hlp n R
sleep 0.3
pin7=$(copy_in n 0 'pinned after')
hlp n PIN "$pin7"
waitline "$tmp/n.out" "^I\\|$pin7\\|text\\|[^|]*\\|[0-9]+\\|[0-9]+\\|[1-9]" 3 >/dev/null || bad "the new pin was not reported"
copy_in n 1 'history after' >/dev/null
stop_helper n
start_helper p "$tmp/main.sock" --state "$s6" --history-store 1 --cleared-at 5000 --pinned-cleared-at 6000
waitline "$tmp/p.out" '\|history after\|' 5 >/dev/null && pass "clears already carried out are not carried out again (history kept)" || bad "history cleared again"
check "...nor the pins" 1 "$(count "$tmp/p.out" "^I\\|$pin7\\|")"
# Settings' Clear while the helper runs: CH with its time clears and is recorded, so the next start keeps what came after.
hlp p R
sleep 0.3
hlp p CH 7000
waitline "$tmp/p.out" '^X\|' 3 >/dev/null || bad "CH 7000 cleared nothing"
sleep 0.2
check "CH with the setting's time is recorded" "GFCLEARS1 7000 6000" "$(cat "$s6/clears" 2>/dev/null)"
copy_in p 0 'after the clear' >/dev/null
hlp p CH
sleep 0.2
check "CH without a time (Search's Clear History) leaves the record" "GFCLEARS1 7000 6000" "$(cat "$s6/clears" 2>/dev/null)"
copy_in p 1 'after search clear' >/dev/null
stop_helper p
start_helper q "$tmp/main.sock" --state "$s6" --history-store 1 --cleared-at 7000 --pinned-cleared-at 6000
waitline "$tmp/q.out" '\|after search clear\|' 5 >/dev/null && pass "a clear carried out while running is not carried out again" || bad "history cleared again at start"
stop_helper q
# No record (a store from before it existed): only what came before the clear goes. The pin (pinned now) is after a pinned clear
# at 1 ms; the history item (copied now) is before a clear an hour ahead.
rm -f "$s6/clears"
later=$(($(date +%s) * 1000 + 3600000))
start_helper r "$tmp/main.sock" --state "$s6" --history-store 1 --cleared-at "$later" --pinned-cleared-at 1
waitline "$tmp/r.out" "^I\\|$pin7\\|" 5 >/dev/null && pass "no record: a pin made after the pinned clear stays" || bad "no record: the pin went"
waitline "$tmp/r.out" '^S\|ok' 5 >/dev/null || bad "helper r did not start"
check "no record: the history from before the clear goes" 0 "$(count "$tmp/r.out" '\|after search clear\|')"
check "...and the record is written" "GFCLEARS1 $later 1" "$(cat "$s6/clears" 2>/dev/null)"
stop_helper r

# --- 10c'. The pinned store is never erased for a rule it breaks (ST-A01) ------------------------------------------------------
# A home folder restored without its modes (0755, 0644): the modes are put back and the pin is shown.
chmod 755 "$s6/pinned"
chmod 644 "$s6/pinned/index.json" "$s6/pinned/$pin7.item"
start_helper ra "$tmp/main.sock" --state "$s6" --cleared-at "$later" --pinned-cleared-at 1
waitline "$tmp/ra.out" "^I\\|$pin7\\|" 5 >/dev/null && pass "a pinned store restored without its modes is read, not erased" || bad "the pin went with the modes"
check "...and its modes are put back" "700 600 600" "$(mode "$s6/pinned") $(mode "$s6/pinned/index.json") $(mode "$s6/pinned/$pin7.item")"
stop_helper ra
# An index that cannot be read: the store is moved beside itself, unread, with its items; the helper starts empty and says so.
printf '{' >"$s6/pinned/index.json"
start_helper rb "$tmp/main.sock" --state "$s6" --cleared-at "$later" --pinned-cleared-at 1
waitline "$tmp/rb.out" '^S\|ok' 5 >/dev/null || bad "helper rb did not start"
aside=$(find "$s6" -maxdepth 1 -name 'pinned.unreadable-*' | head -n 1)
check "an index that cannot be read: the store is set aside with its item, not erased" "no 1 yes" \
  "$([[ -e $s6/pinned ]] && echo yes || echo no) $(find "$s6" -maxdepth 1 -name 'pinned.unreadable-*' | wc -l) $([[ -n $aside && -f $aside/$pin7.item ]] && echo yes || echo no)"
check "...and is not shown" 0 "$(count "$tmp/rb.out" "^I\\|$pin7\\|")"
grep -a -q "the pinned store could not be read and was set aside as pinned.unreadable-" "$tmp/rb.err" && pass "...logged by reason" || bad "the set-aside is not logged"
stop_helper rb
# "Also delete pinned items" covers what was set aside.
env -i PATH=/usr/bin:/bin "$helper" --clear-pinned --state "$s6" </dev/null >/dev/null 2>&1
check "--clear-pinned deletes what was set aside too" "0 0" "$? $(find "$s6" -maxdepth 1 -name 'pinned.unreadable-*' | wc -l)"

# --- 10d. Audit round 2: a clear right after a copy (B-10), a pin that cannot be written (B-09), a device the compositor ends
# (B-15), a shell that does not read (B-14), the clipboard kept when the shell goes ------------------------------------------
s7=$tmp/state7
offers_of() { count "$tmp/$1.out" '^O\|'; }
devices=$(count "$tmp/main.out" '^DEVICE$')
start_helper t "$tmp/main.sock" --state "$s7"
waitline "$tmp/t.out" '^S\|ok' 5 >/dev/null || bad "helper t did not start"
hlp t R
waitline_nth "$tmp/main.out" '^DEVICE$' $((devices + 1)) 3 >/dev/null || bad "helper t has no device"
sleep 0.2
k1=$(copy_in t "$(offers_of t)" 'copied by a password manager')
srv main CLEAR
waitline "$tmp/t.out" "^K\\|$k1\$" 3 >/dev/null && pass "a clear within a minute of a copy is reported (K) for the shell to decide" || bad "no K line after a clear"
srv main CLEAR
sleep 0.3
check "...once only" 1 "$(count "$tmp/t.out" '^K\|')"
k2=$(copy_in t "$(offers_of t)" 'replaced by a blank copy')
o=$(offers_of t)
srv main "SELECT text/plain;charset=utf-8|hex:$(hex '   ')"
approve t "$o" x >/dev/null
waitline "$tmp/t.out" "^K\\|$k2\$" 3 >/dev/null && pass "a blank copy right after one counts as a clear" || bad "no K line after a blank copy"
k3=$(copy_in t "$(offers_of t)" 'pinned, never reported')
hlp t PIN "$k3"
waitline "$tmp/t.out" "^I\\|$k3\\|text\\|[^|]*\\|[0-9]+\\|[0-9]+\\|[1-9]" 3 >/dev/null || bad "the pin was not reported"
srv main CLEAR
sleep 0.3
check "a pinned copy is never reported by a clear" 0 "$(count "$tmp/t.out" "^K\\|$k3")"
# B-09: the pinned item's file cannot be written (a directory in its place): the shell is told, the item stays in the history.
k4=$(copy_in t "$(offers_of t)" 'a pin that cannot be written')
mkdir "$s7/pinned/$k4.item"
hlp t PIN "$k4"
waitline "$tmp/t.out" "^N\\|pin-failed\\|$k4\$" 3 >/dev/null && pass "a pin that cannot be written is reported (N pin-failed)" || bad "no pin-failed line"
last=$(tr "$US" '|' <"$tmp/t.out" | grep -a -E "^I\\|$k4\\|" | tail -n 1)
check "...and the item stays unpinned" 0 "$(field "$last" 7)"
rmdir "$s7/pinned/$k4.item"
# B-15: the compositor ends the device: a new one is made, and copies are recorded again.
devices=$(count "$tmp/main.out" '^DEVICE$')
srv main FINISH
waitline_nth "$tmp/main.out" '^DEVICE$' $((devices + 1)) 3 >/dev/null && pass "a device the compositor ends is made again" || bad "no new device after finished"
sleep 0.3
copy_in t "$(offers_of t)" 'after the device came back' >/dev/null && pass "...and copies are recorded again" || bad "nothing recorded after the new device"
stop_helper t
# B-14: a shell that reads nothing for a while (its thread busy): the helper's lines wait, and it goes on serving pastes.
mkfifo "$tmp/u.in" "$tmp/u.pipe"
exec {upipe}<>"$tmp/u.pipe"
env -i PATH=/usr/bin:/bin "$helper" --display "$tmp/main.sock" --state "$s7" --runtime "$tmp/run/clipboard-u" \
  <"$tmp/u.in" >"$tmp/u.pipe" 2>"$tmp/u.err" &
pid_u=$!
pids+=("$pid_u")
exec {ufd}>"$tmp/u.in"
selections=$(count "$tmp/main.out" '^SELECTION ')
( # in the background: with a helper that blocks on its output, these writes block too
  printf 'R\n'
  for ((i = 1; i <= 12000; i++)); do printf 'Q\037%d\037zz\n' "$i"; done
  printf 'C\037%s\0370\n' "$k3"
) >&"$ufd" &
writer=$!
if waitline_nth "$tmp/main.out" '^SELECTION ' $((selections + 1)) 5 >/dev/null; then
  pasted=$(count "$tmp/main.out" '^PASTED ')
  srv main "PASTE text/plain;charset=utf-8 $tmp/u.paste"
  waitline_nth "$tmp/main.out" '^PASTED ' $((pasted + 1)) 3 >/dev/null && check "a helper whose shell reads nothing still serves a paste" \
    "pinned, never reported" "$(cat "$tmp/u.paste" 2>/dev/null)" || bad "no paste while the shell read nothing"
else
  bad "a helper whose shell reads nothing stopped (its output blocked it)"
fi
wait "$writer" 2>/dev/null
timeout 3 cat <&"$upipe" >"$tmp/u.out"
check "...and every line waited for the shell, in order" "12000 1" "$(count "$tmp/u.out" '^R\|') $(count "$tmp/u.out" "^A\\|$k3\$")"
# The shell goes (its stdin closed) while the helper serves the clipboard: it keeps serving it until another client takes it.
exec {ufd}>&-
sleep 0.5
if kill -0 "$pid_u" 2>/dev/null; then
  pass "the helper that serves the clipboard outlives its shell"
  pasted=$(count "$tmp/main.out" '^PASTED ')
  rm -f "$tmp/u.paste"
  srv main "PASTE text/plain;charset=utf-8 $tmp/u.paste"
  waitline_nth "$tmp/main.out" '^PASTED ' $((pasted + 1)) 3 >/dev/null
  check "...and still serves its item" "pinned, never reported" "$(cat "$tmp/u.paste" 2>/dev/null)"
  srv main "SELECT text/plain;charset=utf-8|hex:$(hex 'another app')"
  for _ in $(seq 1 50); do kill -0 "$pid_u" 2>/dev/null || break; sleep 0.05; done
  wait "$pid_u" 2>/dev/null
  check "...until another client takes the clipboard (exit 0)" 0 "$?"
  grep -a -q "the shell is gone: the clipboard's item is kept" "$tmp/u.err" && pass "...logged by reason" || bad "the kept clipboard is not logged"
else
  wait "$pid_u" 2>/dev/null
  bad "the helper ended with its shell although it served the clipboard"
fi
exec {upipe}<&-
# Without a clipboard to serve, the helper ends with its shell (exit 0).
start_helper w "$tmp/main.sock" --state "$s7"
waitline "$tmp/w.out" '^S\|ok' 5 >/dev/null || bad "helper w did not start"
v="hlp_w"
f=${!v}
exec {f}>&-
# shellcheck disable=SC2154 # set by start_helper (printf -v)
wait "$pid_w" 2>/dev/null
check "a helper that serves nothing ends with its shell (exit 0)" 0 "$?"

# --- 11. --announce (Grassfield Connect, ADR-0103 D4): who copied, never what; nothing kept -----------------------------------
start_server link
mkfifo "$tmp/ann.in"
env -i PATH=/usr/bin:/bin "$helper" --announce --display "$tmp/link.sock" <"$tmp/ann.in" >"$tmp/ann.out" 2>"$tmp/ann.err" &
pid_ann=$!
pids+=("$pid_ann")
exec {hlp_ann}>"$tmp/ann.in"
server_pid=$(pgrep -f -- "--socket $tmp/link.sock" | head -1)
waitline "$tmp/ann.out" '^S\|ok' 5 >/dev/null || bad "--announce did not start"
srv link "SELECT text/plain|hex:$(hex 'before the unlock')"
sleep 0.2
hlp ann R
waitline_nth "$tmp/ann.out" '^C$' 1 3 >/dev/null || bad "--announce: the selection found at the start is not said"
check "--announce: the selection found at the start is never asked about" 0 "$(count "$tmp/ann.out" '^O\|')"
srv link "SELECT text/plain;charset=utf-8|hex:$(hex "$canary")"
approve ann 0 x
check "--announce: an approved text, and the process that wrote it" "P|$server_pid|text|" "$(waitline "$tmp/ann.out" '^P\|' 3)"
srv link "SELECT text/plain|hex:$(hex refused)"
o=$(waitline_nth "$tmp/ann.out" '^O\|' 2 3)
hlp ann N "$(field "$o" 2)"
srv link "SELECT text/plain|hex:$(hex hunter2) x-kde-passwordManagerHint|hex:$(hex secret)"
srv link "SELECT text/uri-list|hex:$(hex 'file:///etc/hostname')"
srv link CLEAR
sleep 0.3
check "--announce: refused, secret, file and cleared copies are not announced" "1 2" "$(count "$tmp/ann.out" '^P\|') $(count "$tmp/ann.out" '^O\|')"
check "--announce: only the approved copy was read" 1 "$(count "$tmp/link.out" '^RECEIVE')"
srv link "SELECT text/plain|hex:200a20"
approve ann 2 x
srv link "SELECT text/plain|hex:$(hex one)"
approve ann 3 x
srv link "SELECT text/plain|hex:$(hex two)" # replaces it before it settled
sleep 0.4
check "--announce: a blank copy and one replaced at once are not announced" 1 "$(count "$tmp/ann.out" '^P\|')"
srv link LOCK
srv link "SELECT text/plain|hex:$(hex 'while locked')"
sleep 0.2
check "--announce: nothing while the session is locked" "5 L|1" "$(count "$tmp/ann.out" '^O\|') $(tr "$US" '|' <"$tmp/ann.out" | tail -1)"
exec {hlp_ann}>&-
wait "$pid_ann" 2>/dev/null
check "--announce ends with its shell (exit 0)" 0 "$?"
env -i PATH=/usr/bin "$helper" --announce --display link.sock </dev/null >/dev/null 2>&1
check "--announce: refused with a relative display" 2 "$?"

# --- 12. No content in the logs, unsupported compositors -----------------------------------------------------------------
if grep -a -q -- "$canary" "$tmp"/*.err; then bad "a copied text reached a log"; else pass "no copied text in any log"; fi
start_server nolock --no-lock-notifier
start_helper e "$tmp/nolock.sock"
# shellcheck disable=SC2154 # set by start_helper (printf -v)
wait "$pid_e" 2>/dev/null
check "a compositor without the lock notifier: unsupported, exit 3" "3 S|unsupported" "$? $(waitline "$tmp/e.out" '^S\|' 1)"

# --- 12. An emoji's insertion (--insert, docs/specs/clipboard.md ES-7): lent for one paste, the former copy given back -----------
# start_insert <name> <server> <glyph, "" for --address>: commands through ins_<name>, output $tmp/<name>.out
start_insert() {
  local name=$1 loan=(--address)
  [[ -z $3 ]] || loan=(--insert "$3")
  mkfifo "$tmp/$name.in"
  env -i PATH=/usr/bin:/bin "$helper" "${loan[@]}" --display "$tmp/$2.sock" <"$tmp/$name.in" >"$tmp/$name.out" 2>"$tmp/$name.err" &
  pids+=($!)
  printf -v "pid_$name" '%s' "$!"
  exec {fd}>"$tmp/$name.in"
  printf -v "ins_$name" '%s' "$fd"
}
ins() {
  local v="ins_$1"
  printf '%s\n' "$2" >&"${!v}"
}
paste_is() { # <what> <server> <mime> <want>
  local out=$tmp/paste.$RANDOM$RANDOM i
  srv "$2" "PASTE $3 $out"
  for ((i = 0; i < 100; i++)); do [[ -s $out ]] && break; sleep 0.02; done
  sleep 0.05
  check "$1" "$4" "$(cat "$out" 2>/dev/null)"
}
said() { waitline "$tmp/$1.out" "^$2\$" "$3" >/dev/null; tail -n 1 "$tmp/$1.out"; }
start_server ins
# The history runs beside it: neither the glyph nor the copy given back is a new copy to it.
start_helper insh "$tmp/ins.sock" --retention 600000
hlp insh R
waitline "$tmp/insh.out" '^S\|ok' 5 >/dev/null
srv ins "SELECT text/plain;charset=utf-8|hex:$(hex 'copied before') text/html|hex:$(hex '<b>copied before</b>') application/x-own|hex:$(hex own)"
sleep 0.2
offers=$(count "$tmp/insh.out" '^O\|')
start_insert i1 ins 🚀
check "insert: the clipboard holds the glyph" READY "$(said i1 READY 5)"
paste_is "insert: a reader before the keys gets it and ends nothing" ins "text/plain;charset=utf-8" 🚀
# The window is a process that reads nothing itself: this server reads for it, as a compositor does for an X11 window.
ins i1 "SENT $$"
sleep 0.8
check "insert: still lent while the window has not read it" READY "$(tail -n 1 "$tmp/i1.out")"
srv ins "OTHER text/plain;charset=utf-8"
waitline "$tmp/ins.out" '^OTHER_READ$' 5 >/dev/null || bad "insert: the other program did not read"
sleep 0.8
check "insert: another program's read, an input method's, is not the paste" READY "$(tail -n 1 "$tmp/i1.out")"
paste_is "insert: the window reads it, however late" ins "text/plain;charset=utf-8" 🚀
check "insert: the read ends the loan" "DONE read" "$(said i1 'DONE read' 5)"
sleep 0.2
paste_is "insert: the copy made before is back" ins "text/plain;charset=utf-8" "copied before"
paste_is "insert: in all its types" ins text/html "<b>copied before</b>"
paste_is "insert: the application's own too" ins application/x-own own
check "insert: the history was asked nothing" "$offers" "$(count "$tmp/insh.out" '^O\|')"
# On a busy computer the window's read and the shell's line come together, in any order.
start_insert i0 ins 🚀
said i0 READY 5 >/dev/null
# shellcheck disable=SC2154
kill -STOP "$pid_i0"
srv ins "PASTE text/plain;charset=utf-8 $tmp/paste.i0"
sleep 0.3
ins i0 "SENT $$"
sleep 0.1
kill -CONT "$pid_i0"
check "insert: a read that comes with the shell's line is the paste" "DONE read" "$(said i0 'DONE read' 5)"
sleep 0.2
paste_is "insert: and the former copy is back again" ins "text/plain;charset=utf-8" "copied before"
# A second one while the first glyph is still lent (the shell ends the first): the former copy is not lost.
start_insert i2 ins é
said i2 READY 5 >/dev/null
start_insert i3 ins œ
sleep 0.2
ins i2 CANCEL
check "insert: another one right after waits for the copy" READY "$(said i3 READY 5)"
ins i3 CANCEL
check "insert: given up" "DONE cancelled" "$(said i3 'DONE cancelled' 5)"
sleep 0.2
paste_is "insert: two in a row, the copy is still there" ins "text/plain;charset=utf-8" "copied before"
# The shell goes away (its end closes the pipes): the copy stays; another copy ends the process.
v=ins_i3
f=${!v}
exec {f}>&-
sleep 0.2
paste_is "insert: the copy outlives the shell" ins "text/plain;charset=utf-8" "copied before"
srv ins "SELECT text/plain|hex:$(hex new)"
# shellcheck disable=SC2154 # set by start_insert (printf -v)
for ((i = 0; i < 100; i++)); do kill -0 "$pid_i3" 2>/dev/null || break; sleep 0.02; done
kill -0 "$pid_i3" 2>/dev/null
check "insert: another copy ends it" 1 $?
# A password is never read, and an empty clipboard is empty again.
receives=$(count "$tmp/ins.out" '^RECEIVE')
srv ins "SELECT text/plain|hex:$(hex motdepasse) x-kde-passwordManagerHint|hex:$(hex secret)"
start_insert i4 ins 🚀
said i4 READY 5 >/dev/null
check "insert: a password was not read" "$receives" "$(count "$tmp/ins.out" '^RECEIVE')"
ins i4 CANCEL
# shellcheck disable=SC2154
wait "$pid_i4" 2>/dev/null
check "insert: nothing to give back, it ends" 0 $?
# A source that never answers does not hold the glyph back for long; a window that never reads is told.
srv ins "SELECT text/plain|hang"
start_insert i5 ins 🚀
check "insert: a copy that cannot be read in time holds nothing up" READY "$(said i5 READY 4)"
ins i5 SENT
check "insert: a window that never reads it is told" "DONE unread" "$(said i5 'DONE unread' 14)"
srv ins LOCK
start_insert i6 ins 🚀
# shellcheck disable=SC2154
wait "$pid_i6" 2>/dev/null
check "insert: refused while the session is locked" "4 LOCKED" "$? $(cat "$tmp/i6.out")"
srv ins UNLOCK

# --- 12b. The address of a browser's page (--address, docs/specs/connect.md CN-25): one copy asked for, the former one given back ------
page='https://example.org/recette?a=1&b=caf%C3%A9#haut'
start_insert a1 ins ""
start_announce_beside() { # what Connect hears of it: nothing
  mkfifo "$tmp/annb.in"
  : >"$tmp/annb.out"
  env -i PATH=/usr/bin:/bin "$helper" --announce --display "$tmp/ins.sock" <"$tmp/annb.in" >"$tmp/annb.out" 2>"$tmp/annb.err" &
  pids+=($!)
  exec {annb}>"$tmp/annb.in"
  echo R >&"$annb"
  waitline "$tmp/annb.out" '^S\|ok' 5 >/dev/null
}
start_announce_beside
check "address: the clipboard is lent" READY "$(said a1 READY 5)"
ins a1 CANCEL
said a1 'DONE cancelled' 5 >/dev/null
srv ins "SELECT text/plain;charset=utf-8|hex:$(hex 'copied before') text/html|hex:$(hex '<b>copied before</b>')"
sleep 0.2
offers=$(count "$tmp/insh.out" '^O\|')
heard=$(count "$tmp/annb.out" '^O\|')
start_insert a2 ins ""
said a2 READY 5 >/dev/null
# (This server writes what is copied, as the compositor does for an X11 window.)
ins a2 "SENT $$ x11"
ins a2 AGAIN
srv ins "SELECT text/plain;charset=utf-8|hex:$(hex "$page") text/plain|hex:$(hex "$page")"
# Asked twice, a busy browser may copy it once more: the loan goes on for that one.
check "address: it need not be asked for again" COPIED "$(said a2 COPIED 5)"
srv ins "SELECT text/plain;charset=utf-8|hex:$(hex "$page") text/plain|hex:$(hex "$page")"
check "address: the page's, as the browser copied it" "ADDRESS $page" "$(said a2 'ADDRESS .*' 5)"
sleep 0.2
paste_is "address: the copy made before is back" ins "text/plain;charset=utf-8" "copied before"
paste_is "address: in all its types" ins text/html "<b>copied before</b>"
check "address: the history was asked nothing" "$offers" "$(count "$tmp/insh.out" '^O\|')"
check "address: neither was Connect" "$heard" "$(count "$tmp/annb.out" '^O\|')"
# Once it is told, the same address copied again is the person's, and stays.
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
srv ins "SELECT text/plain|hex:$(hex "$page")"
sleep 0.3
check "address: copied by the person after it, it stays" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
check "address: which is told once" 1 "$(count "$tmp/a2.out" '^ADDRESS')"
offers=$(count "$tmp/insh.out" '^O\|')
heard=$(count "$tmp/annb.out" '^O\|')
srv ins "SELECT text/plain|hex:$(hex 'copied after')"
sleep 0.2
check "address: the copy after it is one again, for both" "$((offers + 1)) $((heard + 1))" "$(count "$tmp/insh.out" '^O\|') $(count "$tmp/annb.out" '^O\|')"
# A private window marks its copies as a password's: only that mark is asked for, which says who wrote it.
password_reads() { count "$tmp/ins.out" '^RECEIVE text'; }
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
start_insert a3 ins ""
said a3 READY 5 >/dev/null
receives=$(password_reads)
ins a3 "SENT $$ x11"
ins a3 AGAIN
srv ins "SELECT text/plain|hex:$(hex "$page") x-kde-passwordManagerHint|hex:$(hex secret)"
said a3 COPIED 5 >/dev/null
srv ins "SELECT text/plain|hex:$(hex "$page") x-kde-passwordManagerHint|hex:$(hex secret)"
check "address: a private window's is not told" "DONE private" "$(said a3 'DONE private' 5)"
check "address: nor read" "$receives" "$(password_reads)"
sleep 0.2
paste_is "address: and what was copied is back" ins text/plain "copied before"
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
srv ins "SELECT text/plain|hex:$(hex motdepasse) x-kde-passwordManagerHint|hex:$(hex secret)"
sleep 0.3
check "address: a password copied after it stays" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
# GTK 4 marks it with a mark that says nothing: it is taken for the window's.
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
start_insert a8 ins ""
said a8 READY 5 >/dev/null
ins a8 "SENT $$ x11"
srv ins "SELECT text/plain|hex:$(hex "$page") x-kde-passwordManagerHint|hex:"
check "address: a private window's whose mark is empty" "DONE private" "$(said a8 'DONE private' 5)"
sleep 0.2
paste_is "address: and what was copied is back after it" ins text/plain "copied before"
n=0
# Two copies one right after the other: the first one's data goes with it, whether the second is known by then or not.
for gone in hang hex:; do
  n=$((n + 1))
  start_insert "d$n" ins ""
  said "d$n" READY 5 >/dev/null
  ins "d$n" "SENT $$ x11"
  for _ in 1 2 3; do ins "d$n" AGAIN; done
  srv ins "SELECT text/plain|$gone"
  sleep 0.2
  srv ins "SELECT text/plain|hex:$(hex "$page")"
  said "d$n" COPIED 5 >/dev/null
  srv ins "SELECT text/plain|$gone"
  sleep 0.2
  srv ins "SELECT text/plain|hex:$(hex "$page")"
  check "address: the second of two copies ($gone)" "ADDRESS $page" "$(said "d$n" 'ADDRESS .*' 5)"
  sleep 0.2
  paste_is "address: and what was copied is back after them all ($gone)" ins text/plain "copied before"
done
# Two at once: the second comes before the clipboard is lent again. The history records neither, and Connect hears of none.
start_insert e1 ins ""
said e1 READY 5 >/dev/null
offers=$(count "$tmp/insh.out" '^O\|')
heard=$(count "$tmp/annb.out" '^O\|')
ins e1 "SENT $$ x11"
ins e1 AGAIN
# shellcheck disable=SC2154
kill -STOP "$pid_e1"
srv ins "SELECT text/plain|hex:$(hex "$page")"
sleep 0.1
srv ins "SELECT text/plain|hex:$(hex "$page")"
sleep 0.4
kill -CONT "$pid_e1"
check "address: two copies at once" "ADDRESS $page" "$(said e1 'ADDRESS .*' 5)"
sleep 0.2
check "address: neither is one for the history nor for Connect" "$offers $heard" "$(count "$tmp/insh.out" '^O\|') $(count "$tmp/annb.out" '^O\|')"
paste_is "address: and what was copied is back after two at once" ins text/plain "copied before"
# What is no address of a page: a text, two lines, a file, one too long.
for text in 'a word' "https://example.org/
rm" file:///etc/hosts "https://example.org/$(printf 'a%.0s' {1..4200})"; do
  n=$((n + 1))
  start_insert "b$n" ins ""
  said "b$n" READY 5 >/dev/null
  ins "b$n" "SENT $$ x11"
  srv ins "SELECT text/plain|hex:$(hex "$text")"
  check "address: not one ($n)" "DONE none" "$(said "b$n" 'DONE none' 5)"
done
sleep 0.2
paste_is "address: and what was copied is back again" ins text/plain "copied before"
# Another program's copy is not the window's.
srv ins APP
waitline "$tmp/ins.out" '^APP [0-9]' 5 >/dev/null
start_insert a4 ins ""
said a4 READY 5 >/dev/null
ins a4 "SENT $$"
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
srv ins "SELECT text/plain|hex:$(hex "$page")"
check "address: copied by another program" "DONE cancelled" "$(said a4 'DONE cancelled' 5)"
sleep 0.2
check "address: whose copy stays" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
start_insert a9 ins ""
said a9 READY 5 >/dev/null
ins a9 "SENT $$"
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
srv ins "SELECT text/plain|hex:$(hex motdepasse) x-kde-passwordManagerHint|hex:$(hex secret)"
check "address: a password copied in another program" "DONE cancelled" "$(said a9 'DONE cancelled' 5)"
sleep 0.2
check "address: which stays too" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
start_insert c3 ins ""
said c3 READY 5 >/dev/null
ins c3 "SENT $$"
ins c3 CANCEL
said c3 'DONE cancelled' 5 >/dev/null
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
srv ins "SELECT text/plain|hex:$(hex mine)"
sleep 0.3
check "address: and what is copied there when nobody waits any more" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
srv ins APP_END
# A window whose process is not known, and one that is no X11 window while the compositor writes (this server, for the next copies).
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
for whose in "" 0 "$$"; do
  n=$((n + 1))
  start_insert "b$n" ins ""
  said "b$n" READY 5 >/dev/null
  ins "b$n" "SENT $whose"
  srv ins "SELECT text/plain|hex:$(hex "$page")"
  check "address: nobody knows that it is the window's ($whose)" "DONE cancelled" "$(said "b$n" 'DONE cancelled' 5)"
done
# Nobody waits for it any more, and the browser has its keys: the loan goes on until its copy came, which nobody is told of.
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
sleep 0.2
offers=$(count "$tmp/insh.out" '^O\|')
heard=$(count "$tmp/annb.out" '^O\|')
start_insert c1 ins ""
said c1 READY 5 >/dev/null
ins c1 "SENT $$ x11"
ins c1 CANCEL
check "address: cancelled after the keys" "DONE cancelled" "$(said c1 'DONE cancelled' 5)"
srv ins "SELECT text/plain|hex:$(hex "$page")"
sleep 0.3
check "address: that copy is not told" "DONE cancelled" "$(tail -n 1 "$tmp/c1.out")"
paste_is "address: and the former one is back all the same" ins text/plain "copied before"
check "address: neither the history nor Connect was asked" "$offers $heard" "$(count "$tmp/insh.out" '^O\|') $(count "$tmp/annb.out" '^O\|')"
# The same when the shell ends at that moment.
start_insert c2 ins ""
said c2 READY 5 >/dev/null
ins c2 "SENT $$ x11"
exec {ins_c2}>&-
sleep 0.2
srv ins "SELECT text/plain|hex:$(hex "$page")"
sleep 0.3
paste_is "address: and when the shell ended" ins text/plain "copied before"
# A copy that the person makes before the keys left stays.
start_insert a5 ins ""
said a5 READY 5 >/dev/null
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
srv ins "SELECT text/plain|hex:$(hex mine)"
check "address: something was copied before the keys" "DONE cancelled" "$(said a5 'DONE cancelled' 5)"
sleep 0.2
check "address: that copy stays" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
# A private window's that never says who wrote it: its mark is enough, and what was copied is back.
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
start_insert f1 ins ""
said f1 READY 5 >/dev/null
ins f1 "SENT $$ x11"
srv ins "SELECT text/plain|hex:$(hex "$page") x-kde-passwordManagerHint|hang"
check "address: a private window's that does not answer" "DONE private" "$(said f1 'DONE private' 11)"
sleep 0.2
paste_is "address: and what was copied is back after that one" ins text/plain "copied before"
# What may be the person's stays: a password with another mark that says nothing, and a copy that never says who wrote it.
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
start_insert g1 ins ""
said g1 READY 5 >/dev/null
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
ins g1 "SENT $$ x11"
srv ins "SELECT text/plain|hex:$(hex mine) org.nspasteboard.ConcealedType|hex:"
check "address: a password with another mark" "DONE cancelled" "$(said g1 'DONE cancelled' 5)"
sleep 0.2
check "address: which is left alone" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
start_insert g2 ins ""
said g2 READY 5 >/dev/null
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
ins g2 "SENT $$ x11"
srv ins "SELECT image/png|hang"
check "address: a copy that never says who wrote it" "DONE cancelled" "$(said g2 'DONE cancelled' 11)"
sleep 0.2
check "address: which stays too, whoever wrote it" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
# A text of the page that came before its address.
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
start_insert g3 ins ""
said g3 READY 5 >/dev/null
ins g3 "SENT $$ x11"
ins g3 AGAIN
srv ins "SELECT text/plain|hex:$(hex 'a paragraph')"
said g3 COPIED 5 >/dev/null
sleep 0.2
srv ins "SELECT text/plain|hex:$(hex "$page")"
check "address: after a text of the page" "ADDRESS $page" "$(said g3 'ADDRESS .*' 5)"
sleep 0.2
paste_is "address: and what was copied is back after both" ins text/plain "copied before"
# Asked for once more as the first one comes: the shell had not heard of it yet.
start_insert g4 ins ""
said g4 READY 5 >/dev/null
ins g4 "SENT $$ x11"
kill -STOP "$pid_g4"
srv ins "SELECT text/plain|hex:$(hex "$page")"
ins g4 AGAIN
kill -CONT "$pid_g4"
said g4 COPIED 5 >/dev/null
sleep 0.3
srv ins "SELECT text/plain|hex:$(hex "$page")"
check "address: asked for once more as it comes" "ADDRESS $page" "$(said g4 'ADDRESS .*' 5)"
sleep 0.2
paste_is "address: and what was copied is back after that one too" ins text/plain "copied before"
# A window that copies nothing; and nothing was there before: nothing is there after.
srv ins "SELECT text/plain|hex:$(hex motdepasse) x-kde-passwordManagerHint|hex:$(hex secret)"
start_insert a6 ins ""
said a6 READY 5 >/dev/null
ins a6 "SENT $$"
check "address: a window that copies nothing is told" "DONE none" "$(said a6 'DONE none' 10)"
# shellcheck disable=SC2154
wait "$pid_a6" 2>/dev/null
check "address: nothing to give back, it ends" 0 $?
# Asked again and again for nothing: a link copied by hand after that is the person's.
srv ins "SELECT text/plain|hex:$(hex 'copied before')"
start_insert a7 ins ""
said a7 READY 5 >/dev/null
ins a7 "SENT $$ x11"
for _ in 1 2 3 4; do ins a7 AGAIN; done
said a7 'DONE none' 10 >/dev/null
sleep 0.2
paste_is "address: none came, and what was copied is back" ins text/plain "copied before"
taken=$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')
srv ins "SELECT text/plain|hex:$(hex "$page")"
sleep 0.3
check "address: a link copied by hand after it stays" "$taken" "$(count "$tmp/ins.out" '^SELECTION\|^CLEARED')"
env -i PATH=/usr/bin "$helper" --address --insert x --display "$tmp/ins.sock" </dev/null >/dev/null 2>&1
check "address: not with a glyph" 2 $?
exec {annb}>&-
stop_helper insh

# --- 13. The last copy outlives its application (docs/specs/clipboard.md KC-1 to KC-10) ----------------------------------------
start_server kc
start_app() { # a new process for the next copies; its pid in $app
  local n
  n=$(count "$tmp/kc.out" '^APP [0-9]')
  srv kc APP
  app=$(waitline_nth "$tmp/kc.out" '^APP [0-9]' $((n + 1)) 5)
  app=${app#APP }
}
end_app() {
  local n
  n=$(count "$tmp/kc.out" '^APP_ENDED')
  srv kc APP_END
  waitline_nth "$tmp/kc.out" '^APP_ENDED' $((n + 1)) 5 >/dev/null
}
# app_copies <helper> <SELECT's parts> [<X11 pid> [<pids with a window>]]: the copy, the shell's answer, and the time to read it
app_copies() {
  local before seq
  before=$(count "$tmp/$1.out" '^O\|')
  srv kc "SELECT $2"
  seq=$(field "$(waitline_nth "$tmp/$1.out" '^O\|' $((before + 1)) 5)" 2)
  hlp "$1" Y "$seq" org.example.App "${3:-0}" "${4-1234,$app}"
  sleep 0.3
}
selections() { count "$tmp/kc.out" '^SELECTION'; }
offered_again() { # <what> <selections before> <seconds>
  if waitline_nth "$tmp/kc.out" '^SELECTION' $(($2 + 1)) "$3" >/dev/null; then pass "$1"; else bad "$1: nothing was offered"; fi
}
plain="text/plain;charset=utf-8"
rm -rf "$tmp/state-kc"
start_helper kh "$tmp/kc.sock" --keep-only --state "$tmp/state-kc" --runtime "$tmp/run/kept"
hlp kh R
waitline "$tmp/kc.out" '^DEVICE$' 5 >/dev/null || bad "kept: no device"
sleep 0.2

# Beside it, the announcer of Grassfield Connect: what may be sent to a device by itself.
mkfifo "$tmp/kcann.in"
env -i PATH=/usr/bin:/bin "$helper" --announce --display "$tmp/kc.sock" <"$tmp/kcann.in" >"$tmp/kcann.out" 2>"$tmp/kcann.err" &
pid_kcann=$!
pids+=("$pid_kcann")
exec {hlp_kcann}>"$tmp/kcann.in"
hlp kcann R
waitline_nth "$tmp/kcann.out" '^C$' 1 3 >/dev/null || bad "kept: the announcer did not start"

start_app
app_copies kh "$plain|hex:$(hex 'du texte') text/html|hex:$(hex '<b>du texte</b>')"
approve kcann 0 x
check "kept: --announce: the copy, when it is made" "P|$app|text|" "$(waitline_nth "$tmp/kcann.out" '^P\|' 1 3)"
n=$(selections)
end_app
srv kc CLEAR
offered_again "kept: the application ends, its copy is offered again" "$n" 2
approve kcann 1 x
check "kept: --announce: offered again, it is said to be no new copy" "P|$pid_kh|text|kept" "$(waitline_nth "$tmp/kcann.out" '^P\|' 2 3)"
paste_is "kept: its text" kc "$plain" "du texte"
paste_is "kept: under the plain text's other names" kc UTF8_STRING "du texte"
paste_is "kept: its formatted text" kc text/html "<b>du texte</b>"
check "kept: no history, so no item is listed" 0 "$(count "$tmp/kh.out" '^[IXA]\|')"
check "kept: nothing on the disk" "" "$(ls -A "$tmp/state-kc" 2>/dev/null)"

# Its connection ends before its process does: the shell sees no window of it.
start_app
app_copies kh "$plain|hex:$(hex 'plus lent')"
n=$(selections)
srv kc CLEAR
check "kept: the shell is asked about an application that may be leaving" "G|$app" "$(waitline "$tmp/kh.out" "^G\|$app\$" 3)"
hlp kh G "$app" 0
sleep 0.5
check "kept: nothing before its process ends" "$n" "$(selections)"
end_app
offered_again "kept: a process that ends a moment later" "$n" 2
paste_is "kept: its text too" kc "$plain" "plus lent"

# Files: a cut stays a cut, in the formats of GNOME's and KDE's file managers.
start_app
uris=$'file:///tmp/a%20b.txt\r\n'
app_copies kh "text/uri-list|hex:$(hex "$uris") x-special/gnome-copied-files|hex:$(hex $'cut\nfile:///tmp/a%20b.txt') application/x-kde-cutselection|hex:$(hex 1) $plain|hex:$(hex '/tmp/a b.txt')"
n=$(selections)
end_app
srv kc CLEAR
offered_again "kept: files" "$n" 2
paste_is "kept: the files' list" kc text/uri-list "${uris%$'\n'}"
paste_is "kept: a cut, for GNOME" kc x-special/gnome-copied-files $'cut\nfile:///tmp/a%20b.txt'
paste_is "kept: a cut, for KDE" kc application/x-kde-cutselection 1
paste_is "kept: the files' text" kc text/plain "/tmp/a b.txt"

# A picture, byte for byte.
start_app
app_copies kh "image/png|file:$tmp/red.png"
n=$(selections)
end_app
srv kc CLEAR
offered_again "kept: a picture" "$n" 2
srv kc "PASTE image/png $tmp/kept.png"
waitline "$tmp/kc.out" '^PASTED image/png' 5 >/dev/null
cmp -s "$tmp/red.png" "$tmp/kept.png"
check "kept: the picture's own bytes" 0 $?

# An X11 application: the compositor writes for it, the shell names the window in front.
end_app
sleep 300 &
x11=$!
pids+=("$x11")
app_copies kh "$plain|hex:$(hex 'de X11')" "$x11" ""
n=$(selections)
kill "$x11"
srv kc CLEAR
offered_again "kept: an X11 application's copy" "$n" 2
paste_is "kept: its text, from X11" kc "$plain" "de X11"

# What stays empty: an application that empties the clipboard itself, its window still there or, 10 s later, itself still there.
start_app
app_copies kh "$plain|hex:$(hex 'effacé')"
n=$(selections)
asked=$(count "$tmp/kh.out" '^G\|')
srv kc CLEAR
waitline_nth "$tmp/kh.out" '^G\|' $((asked + 1)) 3 >/dev/null
hlp kh G "$app" 1
sleep 0.2
end_app
sleep 0.5
check "kept: a clipboard emptied by its application stays empty" "$n" "$(selections)"
start_app
app_copies kh "$plain|hex:$(hex 'effacé sans fenêtre')"
n=$(selections)
asked=$(count "$tmp/kh.out" '^G\|')
srv kc CLEAR
waitline_nth "$tmp/kh.out" '^G\|' $((asked + 1)) 3 >/dev/null
hlp kh G "$app" 0
sleep 13 # the helper looks for 10 s, counted from when it reads the answer: late on a busy computer
end_app
sleep 0.5
check "kept: also by one that has no window and stays" "$n" "$(selections)"
# A program without a window (wl-copy, what \`pass -c\` runs) ends because the clipboard is emptied.
start_app
app_copies kh "$plain|hex:$(hex 'motdepasse')" 0 1234
end_app
srv kc CLEAR
sleep 0.5
check "kept: never the copy of a program without a window" "$n" "$(selections)"
# A password is never read, and the copy before it is forgotten.
start_app
app_copies kh "$plain|hex:$(hex 'avant')"
receives=$(count "$tmp/kc.out" '^RECEIVE')
srv kc "SELECT $plain|hex:$(hex motdepasse) x-kde-passwordManagerHint|hex:$(hex secret)"
sleep 0.3
end_app
srv kc CLEAR
sleep 0.5
check "kept: a password is not read" "$receives" "$(count "$tmp/kc.out" '^RECEIVE')"
check "kept: nor anything offered after it" "$n" "$(selections)"
# What the shell refuses (a protected application, an authorization) is not kept.
start_app
before=$(count "$tmp/kh.out" '^O\|')
srv kc "SELECT $plain|hex:$(hex 'refusé')"
hlp kh N "$(field "$(waitline_nth "$tmp/kh.out" '^O\|' $((before + 1)) 5)" 2)"
end_app
srv kc CLEAR
sleep 0.5
check "kept: not a copy the shell refuses" "$n" "$(selections)"

# The application ends behind the lock: offered after the unlock.
start_app
app_copies kh "$plain|hex:$(hex 'verrou')"
n=$(selections)
srv kc LOCK
waitline "$tmp/kh.out" '^L\|1$' 3 >/dev/null
end_app
srv kc CLEAR
sleep 0.5
check "kept: nothing is offered behind the lock" "$n" "$(selections)"
srv kc UNLOCK
offered_again "kept: after the unlock" "$n" 3
paste_is "kept: its text after the unlock" kc "$plain" verrou

# An emoji's insertion over it: the process that lends the emoji ends before it gave the copy back.
start_app
app_copies kh "$plain|hex:$(hex 'sous un émoji')"
approve kcann "$(($(count "$tmp/kcann.out" '^O\|') - 1))" x
asked=$(count "$tmp/kcann.out" '^O\|')
start_insert i7 kc 🚀
said i7 READY 5 >/dev/null
end_app
n=$(selections)
# shellcheck disable=SC2154
kill -9 "$pid_i7"
offered_again "kept: an insertion that breaks does not lose the copy" "$n" 2
paste_is "kept: the copy under the emoji" kc "$plain" "sous un émoji"
check "kept: --announce: that one is asked about, never the emoji" $((asked + 1)) "$(count "$tmp/kcann.out" '^O\|')"
start_insert i8 kc 🚀
said i8 READY 5 >/dev/null
ins i8 CANCEL
said i8 'DONE cancelled' 5 >/dev/null
sleep 0.2
paste_is "kept: an insertion over a copy offered again gives it back" kc "$plain" "sous un émoji"
# Nothing says any more whose copy it was: a password manager's would be judged by the window in front now.
check "kept: --announce: neither the emoji nor the copy given back is asked about" "$((asked + 1)) C" "$(count "$tmp/kcann.out" '^O\|') $(tail -n 1 "$tmp/kcann.out")"
exec {hlp_kcann}>&-
# i8 serves the copy it gave back until another one comes, and holds this input open, which it inherited: the announcer is told to end.
kill "$pid_kcann" 2>/dev/null
wait "$pid_kcann" 2>/dev/null

# Clear History: what the person clears does not come back, and what was kept for them leaves the clipboard.
start_app
app_copies kh "$plain|hex:$(hex 'à oublier')"
n=$(selections)
hlp kh CH
end_app
srv kc CLEAR
sleep 0.5
check "kept: a cleared copy does not come back" "$n" "$(selections)"
start_app
app_copies kh "$plain|hex:$(hex 'à oublier aussi')"
n=$(selections)
end_app
srv kc CLEAR
offered_again "kept: offered, then cleared" "$n" 2
cleared=$(count "$tmp/kc.out" '^CLEARED$')
hlp kh CH
waitline_nth "$tmp/kc.out" '^CLEARED$' $((cleared + 1)) 3 >/dev/null
check "kept: Clear History empties the clipboard of it" 0 $?

# The history turned on and off in the same process, with its settings; the clipboard it serves stays.
start_app
app_copies kh "$plain|hex:$(hex 'gardé')"
n=$(selections)
end_app
srv kc CLEAR
offered_again "kept: before the history is turned on" "$n" 2
hlp kh H 1 600000 1 0 0
start_app
app_copies kh "$plain|hex:$(hex 'historique')"
item=$(field "$(waitline "$tmp/kh.out" '^I\|' 3)" 2)
n=$(selections)
end_app
srv kc CLEAR
offered_again "kept: with the history on" "$n" 2
check "kept: the history's item is the one on the clipboard" "A|$item" "$(waitline "$tmp/kh.out" "^A\|$item\$" 3)"
check "kept: no second item for it" 1 "$(count "$tmp/kh.out" '^I\|')"
sleep 0.4
check "kept: the history's store, with the switch" 1 "$(find "$tmp/state-kc/history" -name '*.item' 2>/dev/null | wc -l)"
hlp kh H 0 600000 1 0 0
sleep 0.4
check "kept: the history off deletes its store" 0 "$(find "$tmp/state-kc" -name '*.item' 2>/dev/null | wc -l)"
paste_is "kept: the clipboard stays when the history is turned off" kc "$plain" "historique"

# The shell goes: the copy served stays, as an item of the history does (ADR-0064).
# shellcheck disable=SC2154 # set by start_helper (printf -v)
f=$hlp_kh
exec {f}>&-
sleep 0.3
paste_is "kept: the copy outlives the shell" kc "$plain" "historique"
srv kc "SELECT $plain|hex:$(hex 'une autre')"
# shellcheck disable=SC2154
wait "$pid_kh" 2>/dev/null
check "kept: another copy then ends the helper" 0 $?
for text in "du texte" "plus lent" motdepasse "à oublier" "a b.txt"; do
  ! grep -aqF "$text" "$tmp/kh.err" || bad "kept: the log holds a copy's text"
done

if ((fail)); then exit 1; fi
echo "PASS clipboard_helper: all"
