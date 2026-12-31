#!/usr/bin/env bash
# The session's keys as the sheets and the menus ask for them (shell/platform/SessionKeys.qml; docs/specs/shortcuts.md KS12;
# stability audit ST-C08): the real SessionKeys, offscreen, without a compositor (session_keys.d/probe.qml).
#   1 the signs of the keyboard in use (keysigns.lua) are no longer read in place by the first sheet that asks: making a
#     SessionKeys returns before the file is read, and the list comes once, whole, with the signs of that keyboard;
#   2 without the file the list comes all the same.
# Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for v in $(compgen -e); do
  case $v in GRASSFIELD_* | QS_*) unset "$v" ;; esac
done
cd "$root"
command -v qs >/dev/null || { echo "SKIP: session_keys: qs is not installed"; exit 0; }
fail=0
check() { if "$@"; then echo "PASS: session_keys: $desc"; else echo "FAIL: session_keys: $desc"; fail=1; fi; }
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/session-keys.XXXXXX")
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
trap 'rm -rf "$tmp" "$rt"' EXIT

# A dev session reads <shell>/../config/hypr/grassfield/keysigns.lua: the repository's own, or none.
run() { # run NAME SIGNS(file|none)
  local dir="$tmp/$1"
  mkdir -p "$dir/shell" "$dir/home" "$dir/state" "$dir/settings" "$dir/config/hypr/grassfield"
  mkdir -m 700 "$dir/cache"
  for entry in shell/*; do
    [[ $entry == shell/shell.qml ]] || ln -s "$root/$entry" "$dir/shell/${entry#shell/}"
  done
  cp tests/shell/session_keys.d/probe.qml "$dir/shell/shell.qml"
  [[ $2 == none ]] || cp config/hypr/grassfield/keysigns.lua "$dir/config/hypr/grassfield/"
  env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u DBUS_SESSION_BUS_ADDRESS HOME="$dir/home" \
    GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$dir/state" GRASSFIELD_CONFIG_HOME="$dir/settings" GRASSFIELD_LANG=en LC_ALL=C.UTF-8 PROBE_SIGNS="$2" \
    GRASSFIELD_TRANSLATIONS_DIR="$root/.dev/translations" QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}" \
    XDG_RUNTIME_DIR="$rt" XDG_CACHE_HOME="$dir/cache" QT_QPA_PLATFORM=offscreen timeout 60 qs -p "$dir/shell" --no-color >"$dir/out" 2>&1 || true
  desc="$3: $(grep -o 'session-keys: .*' "$dir/out" | head -n 1 || true)"
  check grep -q "session-keys: PASS" "$dir/out"
  grep -q "session-keys: PASS" "$dir/out" || tail -n 15 "$dir/out" | cut -c1-400
  desc="$3: no warning from SessionKeys"
  check bash -c '! grep -E "SessionKeys\.qml" "$1" | grep -iE "warn|error"' _ "$dir/out"
}
run signs file "the keys of a French keyboard, read beside the interface"
run none none "without the file of the signs"
exit "$fail"
