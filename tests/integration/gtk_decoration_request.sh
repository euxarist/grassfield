#!/usr/bin/env bash
# What a GTK window tells a compositor about its title bar, read from the client itself (WAYLAND_DEBUG) under a headless sway, which
# offers both decoration protocols as Hyprland does. The plugin decides on it who draws the bar (docs/specs/compositor.md P9; GF-RQ-102):
#  * GTK 3 with a header bar asks KDE's server-decoration for client mode; without one, for server mode;
#  * GTK 4 and libadwaita with a header bar bind a decoration manager, make no decoration object, and draw a frame of their own: the
#    window geometry starts inside the surface (their shadow), which is what the plugin reads;
#  * GTK 4 without a header bar asks for server mode and its geometry is its surface.
# A toolkit that changes one of these gives its apps two title bars, or none. The plugin's own answer: tests/compositor/decorations.sh.
# Needs sway and python3 with PyGObject; a toolkit without introspection data is a SKIP.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for tool in sway python3; do
  command -v "$tool" >/dev/null || { echo "SKIP: gtk_decoration_request needs $tool"; exit 0; }
done
python3 -I -c 'import gi' 2>/dev/null || { echo "SKIP: gtk_decoration_request needs PyGObject"; exit 0; }
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/gtk-deco.XXXXXX")
sway_pid=""
stop_all() { [[ -n $sway_pid ]] && kill "$sway_pid" 2>/dev/null; wait 2>/dev/null; rm -rf "$tmp"; }
trap stop_all EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
wait_until() { local n=$(($1 * 10)); shift; while ((n-- > 0)); do "$@" && return 0; sleep 0.1; done; return 1; }

mkdir -m 700 "$tmp/run"
printf 'output HEADLESS-1 resolution 1280x800\nxwayland disable\n' >"$tmp/sway.conf"
# A copy: the installed one may hold a file capability, which a container cannot give.
cp "$(command -v sway)" "$tmp/sway"
env -i PATH="$PATH" HOME="$tmp" XDG_RUNTIME_DIR="$tmp/run" WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman \
  "$tmp/sway" -c "$tmp/sway.conf" >"$tmp/sway.log" 2>&1 &
sway_pid=$!
display=""
found_display() { display=$(cd "$tmp/run" && compgen -G 'wayland-*' | grep -v lock | head -n 1); [[ -n $display ]]; }
wait_until 20 found_display || { echo "FAIL: sway starts [$(tail -n 1 "$tmp/sway.log")]"; exit 1; }

# said <case> <args...>: "managers objects mode inset": the decoration managers bound, the objects made, the last KDE mode asked (or
# none) and whether the last window geometry starts inside the surface
said() {
  local log=$tmp/$1.log
  shift
  env -i PATH="$PATH" HOME="$tmp" XDG_RUNTIME_DIR="$tmp/run" WAYLAND_DISPLAY="$display" GDK_BACKEND=wayland GSK_RENDERER=cairo \
    GTK_A11Y=none NO_AT_BRIDGE=1 GSETTINGS_BACKEND=memory DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent WAYLAND_DEBUG=1 \
    timeout 20 python3 -I "$@" >"$log" 2>&1
  python3 -I - "$log" <<'PY'
import re, sys
log = open(sys.argv[1], errors="replace").read()
managers = len(re.findall(r'\.bind\(\d+, "(?:org_kde_kwin_server_decoration_manager|zxdg_decoration_manager_v1)"', log))
objects = len(re.findall(r"(?:org_kde_kwin_server_decoration_manager[@#]\d+\.create|zxdg_decoration_manager_v1[@#]\d+\.get_toplevel_decoration)\(", log))
modes = re.findall(r"org_kde_kwin_server_decoration[@#]\d+\.request_mode\((\d+)\)", log)
geometry = re.findall(r"set_window_geometry\((-?\d+), (-?\d+), \d+, \d+\)", log)
inset = "none" if not geometry else "inside" if int(geometry[-1][0]) >= 2 and int(geometry[-1][1]) >= 2 else "whole"
print(managers > 0 and "bound" or "unbound", objects, modes[-1] if modes else "none", inset)
PY
}
has() { python3 -I -c "import gi; gi.require_version('$1', '$2'); from gi.repository import $1" 2>/dev/null; }
bar=$root/tests/fixtures/gtk-headerbar.py
if has Gtk 3.0; then
  got=$(said gtk3-bar "$bar" 3 2)
  desc="GTK 3, a header bar: KDE's client mode [$got]"
  check bash -c '[[ $1 == "bound "[1-9]*" 1 "* ]]' _ "$got"
  got=$(said gtk3-plain "$bar" 3 2 plain plain plain)
  desc="GTK 3, no header bar: KDE's server mode [$got]"
  check bash -c '[[ $1 == "bound "[1-9]*" 2 "* ]]' _ "$got"
else
  echo "SKIP: gtk_decoration_request: no GTK 3 introspection data"
fi
if has Gtk 4.0; then
  got=$(said gtk4-bar "$bar" 4 2)
  desc="GTK 4, a header bar: a manager bound, no object, a frame of its own around the window [$got]"
  check test "$got" = "bound 0 none inside"
  got=$(said gtk4-plain "$bar" 4 2 plain plain plain)
  desc="GTK 4, no header bar: KDE's server mode, no frame of its own [$got]"
  check bash -c '[[ $1 == "bound "[1-9]*" 2 whole" ]]' _ "$got"
else
  echo "SKIP: gtk_decoration_request: no GTK 4 introspection data"
fi
if has Adw 1; then
  got=$(said adw "$root/tests/fixtures/adw-specimen.py" 2)
  desc="libadwaita: the same as GTK 4 with a header bar [$got]"
  check test "$got" = "bound 0 none inside"
else
  echo "SKIP: gtk_decoration_request: no libadwaita introspection data"
fi
exit "$fail"
