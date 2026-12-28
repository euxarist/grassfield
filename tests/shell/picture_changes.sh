#!/usr/bin/env bash
# One picture shown in several places at once (a desktop icon, a Dock stack, Search): each place tells its content in its own way, and
# in 1.0.0-rc16 two of them asked for a new copy in turn for as long as both were shown, 24 helper runs a second inside the shell's own
# limit of processor time. The real DesktopIcon and StackIcon over the real ThemeIcons and image-copy.py, offscreen: once a picture is
# shown nothing more is asked, and a picture written in place, replaced under its name or put back is still drawn again.
# The probe is tests/shell/picture_changes.d/pictures.qml. Plain shell test: PASS/FAIL lines, non-zero on failure.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 2
ui/i18n/build-direct.sh >/dev/null || exit 1
# In /tmp, one of the places the helper accepts a picture from (image-copy.py ROOTS), whatever GRASSFIELD_TEST_TMP is.
tmp=$(mktemp -d /tmp/picture-changes.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
fail=0
check() { # <what> <exit status>
  if [[ $2 -eq 0 ]]; then echo "PASS: picture changes: $1"; else echo "FAIL: picture changes: $1"; fail=1; fi
}

mkdir -m 700 "$tmp"/{cfg,home,runtime,cache,state,config}
for entry in shell/*; do
  [[ $(basename "$entry") == shell.qml ]] || ln -s "$root/$entry" "$tmp/cfg/$(basename "$entry")"
done
cp tests/shell/picture_changes.d/pictures.qml "$tmp/cfg/shell.qml"
square() { # <colour> <file>
  printf '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64"><rect width="64" height="64" fill="%s"/></svg>' "$1" | rsvg-convert -o "$2"
}
square red "$tmp/home/photo.png" && square blue "$tmp/other.png" || exit 1

rc=0
env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u GRASSFIELD_SESSION \
  GRASSFIELD_DEV=1 HOME="$tmp/home" XDG_RUNTIME_DIR="$tmp/runtime" XDG_CACHE_HOME="$tmp/cache" XDG_CONFIG_HOME="$tmp/home/.config" \
  XDG_DATA_HOME="$tmp/home/.local/share" XDG_STATE_HOME="$tmp/home/.local/state" GRASSFIELD_STATE_HOME="$tmp/state" \
  GRASSFIELD_CONFIG_HOME="$tmp/config" GRASSFIELD_TEST_TMP="$tmp" QT_QPA_PLATFORM=offscreen GRASSFIELD_LANG=en \
  QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" PROBE_PICTURE="$tmp/home/photo.png" PROBE_OTHER="$tmp/other.png" \
  timeout -k 3 90 qs -p "$tmp/cfg" --no-color >"$tmp/log" 2>&1 || rc=$?
steps=0
while IFS= read -r line; do
  steps=$((steps + 1))
  name=${line#*probe: } name=${name%%: rest=*}
  [[ $line == *" rest=0 "* ]]; check "$name: nothing is asked once it is shown" $?
  want=${line#*expected=} want=${want%% *} got=${line#*new=} got=${got%% *}
  [[ $want == null || $want == "$got" ]]; check "$name: a new copy only for a new content (new $got, expected $want)" $?
  [[ $line == *" shown=true" ]]; check "$name: a picture is shown" $?
done < <(grep -E 'probe: .*: rest=' "$tmp/log")
[[ $rc == 0 && $steps == 7 ]] && grep -q 'probe: done' "$tmp/log"
check "the probe went through its seven steps ($steps, rc $rc)" $?
((fail == 0)) || grep -vE 'usedbeforedeclared' "$tmp/log" | tail -n 20

# The rule that keeps it so: a view tells the content by a property of its own, never in the binding of a source.
! grep -rnE 'source:.*pictureContent' shell --include='*.qml'
check "no source is bound to ThemeIcons.pictureContent" $?
exit $fail
