#!/usr/bin/env bash
# A folder with no room left (stability audit of 2026-12-30, ST-C02 and ST-C09, as the bench showed them): Quickshell 0.3.2 warns "Atomic
# commit failed", then says `saved` for a short text that a full disk did not take. The real writers of the shell, on a tmpfs of 256 KB
# filled to its last page:
#   - the shell's beat and the lock's state go on, written over the file that is there, so that the probe and the UI go on reading them;
#   - a file the shell keeps (StateFile) knows that it was refused, and is written once there is room;
#   - after a minute the person is told, once (FailureNotice "noRoom");
#   - with room again each is a new file as before; each says so once in the journal.
# The full folder needs a file system of its own: GRASSFIELD_TEST_FULL names one (a small tmpfs the user can write), else one is mounted in a
# user namespace; with neither, SKIP. Plain shell test: PASS/FAIL lines, non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
unset QT_QPA_PLATFORMTHEME
command -v qs >/dev/null || { echo "SKIP: full_folder needs Quickshell (qs): NOT VERIFIED"; exit 0; }
if [[ -z ${GRASSFIELD_TEST_FULL:-} ]]; then
  if ! unshare --user --map-current-user --mount --keep-caps true 2>/dev/null; then
    echo "SKIP: full_folder: no small file system in GRASSFIELD_TEST_FULL, and no user namespace to mount one in: NOT VERIFIED"
    exit 0
  fi
  exec unshare --user --map-current-user --mount --keep-caps bash -c '
    dir=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/full-folder.XXXXXX")
    if ! mount -t tmpfs -o size=256k,mode=0700 tmpfs "$dir" 2>/dev/null; then
      echo "SKIP: full_folder: no tmpfs can be mounted here: NOT VERIFIED"; rmdir "$dir"; exit 0
    fi
    status=0
    GRASSFIELD_TEST_FULL=$dir bash "$1" || status=$?
    umount "$dir" 2>/dev/null && rmdir "$dir"
    exit "$status"' _ "$0"
fi
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/full-folder.XXXXXX")
rt=$GRASSFIELD_TEST_FULL/rt
size=$(df --output=size -k "$GRASSFIELD_TEST_FULL" | tail -n 1)
((size <= 1024)) || { echo "FAIL: GRASSFIELD_TEST_FULL has $size KB: a file system of 1 MB at most is filled here"; rmdir "$tmp"; exit 1; }
runner=""
trap '[[ -z $runner ]] || kill "$runner" 2>/dev/null; rm -rf "$tmp" "$rt"' EXIT
fail=0
check() { if "$@"; then echo "PASS: full folder: $desc"; else echo "FAIL: full folder: $desc"; fail=1; fi; }

cfg=$tmp/cfg
mkdir -p "$cfg" "$tmp/home" "$tmp/state" "$tmp/config" "$tmp/cache" "$tmp/control"
mkdir -m 700 "$rt"
for entry in shell/*; do
  name=$(basename "$entry")
  [[ $name == shell.qml ]] || ln -s "$root/$entry" "$cfg/$name"
done
cp tests/shell/full_folder.d/probe.qml "$cfg/shell.qml"
step() { echo "$1" >"$tmp/control/step"; }
step before
# (Quickshell's own log and sockets go to the runtime folder too: it is made before the folder is filled.)
env -u WAYLAND_DISPLAY -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u GRASSFIELD_DEV -u GRASSFIELD_VISUAL_FIXTURES HOME="$tmp/home" \
  GRASSFIELD_SESSION=1 GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" XDG_RUNTIME_DIR="$rt" \
  XDG_CACHE_HOME="$tmp/cache" HYPRLAND_INSTANCE_SIGNATURE=full-folder QT_QPA_PLATFORM=offscreen GRASSFIELD_LANG=en \
  FULL_FOLDER_CONTROL="$tmp/control" QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" timeout 170 qs -p "$cfg" --no-color >"$tmp/log" 2>&1 &
runner=$!
beat=$rt/grassfield-shell-beat
lock=$rt/grassfield-lock-state-full-folder
beat_n() { local pid n=0; read -r pid n <"$beat" 2>/dev/null || true; echo "${n:-0}"; }
lock_n() { local n; n=$(grep -o '"seq":[0-9]*' "$lock" 2>/dev/null || true); echo "${n#*:}"; }
for _ in $(seq 1 200); do [[ -s $beat && -s $lock && -s $rt/kept.json ]] && break; sleep 0.1; done
desc="with room, the three files are there"
check test -s "$beat" -a -s "$lock" -a "$(cat "$rt/kept.json" 2>/dev/null)" = "the first text"

# To the last page: dd ends at ENOSPC. A new file still has an inode, and no page.
dd if=/dev/zero of="$rt/fill" bs=4k 2>/dev/null || true
: >"$rt/new"
desc="the folder is full (the control: a few bytes do not go into a new file)"
check bash -c '! echo x >"$1" 2>/dev/null' _ "$rt/new"
sleep 4
step full
b1=$(beat_n) l1=$(lock_n)
sleep 7
b2=$(beat_n) l2=$(lock_n)
desc="the shell's beat goes on over the file that is there ($b1, then $b2)"
check test "$b2" -gt "$b1"
desc="the lock's state goes on over the file that is there (${l1:-none}, then ${l2:-none}): the session does not read locked"
check test "${l2:-0}" -gt "${l1:-0}"
desc="the file the shell keeps still has its first text, whole"
check test "$(cat "$rt/kept.json")" = "the first text"
desc="the journal says once that the beat, the lock's state and the kept file were refused"
check bash -c '[[ $(grep -c "the liveness beat could not be written" "$1") == 1 && $(grep -c "the lock state could not be published as a new file" "$1") == 1 && $(grep -c "kept.json could not be written" "$1") == 1 ]]' _ "$tmp/log"

# (The next try of a new file: the 20th beat, a minute after the start.)
for _ in $(seq 1 700); do grep -q "noRoom failed" "$tmp/log" && break; sleep 0.1; done
desc="after a minute without room the person is told, once"
check test "$(grep -c "noRoom failed" "$tmp/log")" = 1

rm -f "$rt/fill" "$rt/new"
for _ in $(seq 1 60); do [[ $(cat "$rt/kept.json" 2>/dev/null) == "the second text" ]] && break; sleep 0.1; done
desc="with room again the kept file has its last text"
check test "$(cat "$rt/kept.json")" = "the second text"
inode=$(stat -c %i "$lock")
for _ in $(seq 1 150); do [[ $(stat -c %i "$lock" 2>/dev/null) != "$inode" ]] && break; sleep 0.1; done
desc="with room again the lock's state is a new file, and the journal says so"
check bash -c '[[ $2 != "$3" ]] && grep -q "the lock state is published again" "$1" && grep -q "kept.json is written again" "$1"' _ "$tmp/log" "$inode" "$(stat -c %i "$lock")"
step end
wait "$runner" || true
runner=""
desc="the marker of the lock is read back after its write, then written over the old one (the same rule, in Lock.qml)"
check bash -c 'grep -q "ok = marker.saveOk && markerHas(line);" "$1" && grep -q "ok = markerHas(line);" "$1"' _ shell/security/lock/Lock.qml
((fail == 0)) || { echo "--- log"; tail -n 40 "$tmp/log"; }
exit "$fail"
