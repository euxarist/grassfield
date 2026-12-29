#!/usr/bin/env bash
# What the lock surfaces show, prepared while the session is unlocked (shell/security/lock/LockStills.qml), made here as Lock.qml makes
# it: each output has its backdrop, a plain colour on one and a prepared picture on the other, the account picture is decoded, and Qt has nothing to say about it. It said at every start of the
# security process that an item was "not placed in the graphics scene" (GF-RQ-404). Offscreen; no lock, no bus, no compositor.
# Plain shell test: prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
command -v qs >/dev/null || { echo "SKIP: lock_stills needs Quickshell (qs): NOT VERIFIED"; exit 0; }
unset QT_QPA_PLATFORMTHEME
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/lock-stills.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/runtime" "$tmp/home" "$tmp/state/grassfield" "$tmp/cfg"
chmod 700 "$tmp/runtime"
echo '{"screens": [{"name": "ONE-1", "x": 0, "y": 0, "width": 800, "height": 600, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
  {"name": "TWO-1", "x": 800, "y": 0, "width": 800, "height": 600, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}]}' >"$tmp/screens.json"
# What the desktop last showed: a colour, and a picture that was prepared (the cache of a development process, beside its shell folder).
prepared=$tmp/.dev/cache/wallpapers/prepared name=0123456789abcdef0123456789abcdef
mkdir -p "$prepared"
cp ui/Grassfield/Ui/textures/mist-grain.png "$prepared/$name.png"
echo '{"shown": {"ONE-1": {"kind": "color", "color": "#1A2B3C"}, "TWO-1": {"kind": "picture", "file": "'"$prepared/$name.png"'"}}}' >"$tmp/state/grassfield/wallpaper.json"
for entry in shell/*; do
  name=$(basename "$entry")
  [[ $name == shell.qml || $name == security.qml ]] || ln -s "$root/$entry" "$tmp/cfg/$name"
done
cp tests/security/lock_stills.d/probe.qml "$tmp/cfg/shell.qml"
out=$(env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u GRASSFIELD_SESSION -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u GRASSFIELD_VISUAL_FIXTURES \
  GRASSFIELD_DEV=1 QS_NO_RELOAD_POPUP=1 HOME="$tmp/home" XDG_RUNTIME_DIR="$tmp/runtime" GRASSFIELD_STATE_HOME="$tmp/state/grassfield" XDG_STATE_HOME="$tmp/state" \
  GRASSFIELD_CONFIG_HOME="$tmp/home/config" QT_QPA_PLATFORM="offscreen:configfile=$tmp/screens.json" QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" GRASSFIELD_LANG=en \
  LOCK_STILLS_PICTURE="$root/ui/Grassfield/Ui/textures/mist-grain.png" timeout 60 qs -p "$tmp/cfg" --no-color 2>&1) || true
fail=0
if grep -q "lock-stills: PASS" <<<"$out"; then
  echo "PASS: the lock's backdrop and account picture are ready"
else
  echo "FAIL: the lock's backdrop and account picture are ready"
  grep -E "lock-stills:|rror|WARN" <<<"$out" | head -20 || tail -20 <<<"$out"
  fail=1
fi
if said=$(grep -E "LockStill" <<<"$out"); then
  echo "FAIL: nothing said about it: $said"
  fail=1
else
  echo "PASS: nothing said about it"
fi
exit "$fail"
