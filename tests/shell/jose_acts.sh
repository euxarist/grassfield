#!/usr/bin/env bash
# What José does in Grassfield's own apps (ADR-0123 D-8; docs/specs/say.md section 6), end to end: the real list of actions and the real services, offscreen,
# in a session that is not a dev one, with stand-ins for Memos and for the file manager. A folder opens, the words of a memo reach Memos on its
# standard input and no other way, one after the other, and come back in a notice when Memos fails; a picture of the screen only opens the capture's
# toolbar. No bus and no compositor. Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for v in $(compgen -e); do
  case $v in GRASSFIELD_* | QS_*) unset "$v" ;; esac
done
cd "$root"
command -v qs >/dev/null || { echo "SKIP: jose_acts: Quickshell (qs) is not installed"; exit 0; }
fail=0
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/jose-acts.XXXXXX")
rt=$(mktemp -d "${TMPDIR:-/tmp}/gf-rt.XXXXXX")
trap 'rm -rf "$tmp" "$rt"' EXIT
mkdir -p "$tmp/cfg/search" "$tmp/bin" "$tmp/data/applications"
for entry in shell/* shell/search/*; do
  case $entry in shell/shell.qml | shell/search | shell/search/SearchPanel.qml) ;; *) ln -s "$root/$entry" "$tmp/cfg/${entry#shell/}" ;; esac
done
# The panel needs a layer-shell backend (offscreen has none).
printf 'import QtQuick\n\nItem {\n    property var controller\n}\n' >"$tmp/cfg/search/SearchPanel.qml"
cp tests/shell/jose_acts.d/probe.qml "$tmp/cfg/shell.qml"
for tool in wpctl pactl pw-play gsettings hyprsunset hyprctl systemd-run systemctl nmcli bluetoothctl gio grassfield-nightshift localsearch plocate; do
  printf '#!/bin/sh\necho "%s $*" >>"$RAN"\n' "$tool" >"$tmp/bin/$tool"
done
# Memos: its options, then what it reads. It fails for a text that says so.
cat >"$tmp/bin/grassfield-memos" <<'M'
#!/bin/sh
text=$(cat)
echo "memos $* [$text]" >>"$RAN"
case $text in *fails*) exit 1 ;; esac
M
printf '[Desktop Entry]\nType=Application\nName=Memos\nExec=%s/bin/grassfield-memos\n' "$tmp" >"$tmp/data/applications/org.grassfield.Memos.desktop"
chmod +x "$tmp"/bin/*
mkdir -p "$tmp/home" "$tmp/config" "$tmp/state"
mkdir -pm 700 "$tmp/cache" "$rt/run"
env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent \
  PATH="$tmp/bin:$PATH" HOME="$tmp/home" GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" GRASSFIELD_LANG=en \
  LC_ALL=C.UTF-8 QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}" XDG_RUNTIME_DIR="$rt/run" \
  XDG_CACHE_HOME="$tmp/cache" XDG_CONFIG_HOME="$tmp/config" XDG_STATE_HOME="$tmp/state" XDG_DATA_HOME="$tmp/data" PIPEWIRE_REMOTE=none \
  QT_QPA_PLATFORM=offscreen RAN="$tmp/ran" timeout 40 qs -p "$tmp/cfg" --no-color >"$tmp/out" 2>&1 || true

if grep -q "jose-acts: PASS" "$tmp/out"; then
  echo "PASS: jose_acts: a folder, a memo and the capture's toolbar, and what cannot be undone or kept is not offered"
else
  echo "FAIL: jose_acts: $(grep -o 'jose-acts: .*' "$tmp/out" | head -n 1 || true)"
  grep -v "hyprland" "$tmp/out" | tail -n 20
  fail=1
fi
expect() {
  if [[ $(grep -c -xF -- "$2" "$tmp/ran") == "$3" ]]; then echo "PASS: jose_acts: $1"; else
    echo "FAIL: jose_acts: $1: $(cat "$tmp/ran")"
    fail=1
  fi
}
expect "the folder opened in the person's file manager" "gio open file://$tmp/home/Downloads" 1
expect "the words of the memo came on the standard input" "memos --new [buy milk]" 1
expect "the next one too" "memos --new [this fails]" 1
exit $fail
