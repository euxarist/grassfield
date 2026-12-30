#!/usr/bin/env bash
# A wireless display (docs/specs/wireless-display.md; ADR-0118) under the real Quickshell, offscreen: tests/shell/wireless_display.d/harness.qml on a
# staged shell whose services/WirelessDisplay reads the displays and asks Hyprland and the share picker of the harness (services/TestDesk.qml: a
# socket of its own for Hyprland), with short waits. The engine is a pretend one that speaks its protocol (cast-helper.py): a connection as a
# display more and as a copy, a code, a refusal, a share not given, a receiver that goes, one that ends it, a package missing, one that says nothing,
# a crash, a program that does not end, one that says more than it may. At each end the output is gone and nothing of ours runs.
# Then what the harness cannot see: every program that began has ended, the search ran only with the panel, the unit removes the output when the
# shell stops, and the program is the package's by its whole path. No Hyprland here: the output on a real one is docs/specs/wireless-display.md
# section 9. Prints PASS or FAIL; exits non-zero on failure.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
export STAGE_SED='/^\/\/ A wireless display \(docs/,$ {
s/(Compositor|Screens|SharePicker)\./TestDesk./g
s/target: (Screens|Compositor)$/target: TestDesk/
s/stopMs: 8000/stopMs: 1200/
s/outputMs: 15000/outputMs: 1000/
s/startMs: 20000/startMs: 1500/
}'
# A socket's path has 107 characters at most, and the runner's folder may be long.
tmp=$(mktemp -d /tmp/gfwd.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
export GF_HARNESS_SOCKET=$tmp/hypr CAST_LOG=$tmp/log GRASSFIELD_CAST_HELPER=$here/wireless_display.d/cast-helper.py GRASSFIELD_DOUBLETAKE=$tmp/doubletake PACMAN_HAS=$tmp/has
# The program for AirPlay is there or not (the pretend engine does its work); a package is in a repository when PACMAN_HAS has its name.
mkdir "$tmp/bin" "$tmp/has"
printf '#!/bin/sh\n:\n' | tee "$tmp/doubletake" >/dev/null
printf '#!/bin/sh\n[ "$*" = "-Spdd --noconfirm --print-format %%n -- $6" ] && [ -e "$PACMAN_HAS/$6" ]\n' >"$tmp/bin/pacman"
chmod +x "$tmp/doubletake" "$tmp/bin/pacman"
export PATH=$tmp/bin:$PATH
: >"$CAST_LOG"
fail=0
"$here/panel_stub.d/run.sh" wireless_display services || fail=1
check() { if "$@"; then echo "PASS: wireless_display: $desc"; else echo "FAIL: wireless_display: $desc"; fail=1; fi; }
if command -v qs >/dev/null; then
  desc="no pretend program is left"
  left() { local p; for p in $(sed -n 's/^run //p' "$CAST_LOG"); do [[ ! -d /proc/$p ]] || return 1; done; [[ -s $CAST_LOG ]]; }
  check left
  desc="the search is on while the panel looks, off while a display connects, and what it is asked holds no token of the portal"
  check bash -c 'grep -q "\"discover\",\"on\":true" "$1" && grep -q "\"discover\",\"on\":false" "$1" && ! grep -qi "token" "$1"' _ "$CAST_LOG"
fi
desc="the unit removes the output when the shell stops for good"
check grep -qx "ExecStopPost=-/bin/sh -c 'exec timeout 2 hyprctl output remove GF-WIRELESS >/dev/null 2>&1'" "$root/packaging/systemd/grassfield-shell.service"
desc="in the session the program is the package's, by its whole path"
check grep -q 'program: Mode.dev ? Mode.devValue("CAST_HELPER") : "/usr/bin/cast-helper"' "$root/shell/services/WirelessDisplay.qml"
check grep -q 'airplayProgram: Mode.dev ? Mode.devValue("DOUBLETAKE") : "/usr/bin/doubletake"' "$root/shell/services/WirelessDisplay.qml"
desc="Hyprland has the output's whole time to read a request: one whose asker left before is forgotten (seen on Hyprland 0.57)"
check grep -q 'line: request, answerMs: root.outputMs}' "$root/shell/services/WirelessDisplay.qml"
desc="what can be installed is what pacman knows"
parts() { PATH="$tmp/bin:$PATH" sh "$root/shell/services/wireless-parts.sh" "grassfield-cast-helper=${1:-$tmp/none}" "doubletake=$tmp/doubletake" | tr '\n' ,; }
touch "$tmp/doubletake" && chmod +x "$tmp/doubletake"
check test "$(parts)" == "grassfield-cast-helper none,doubletake present,"
touch "$tmp/has/cast-helper"
rm "$tmp/doubletake"
desc="another repository's cast-helper is not ours to install; one that is there already works, whoever brought it"
check test "$(parts)" == "grassfield-cast-helper none,doubletake none,"
check test "$(parts "$GRASSFIELD_CAST_HELPER")" == "grassfield-cast-helper present,doubletake none,"
touch "$tmp/has/grassfield-cast-helper"
desc="Grassfield's own package is offered when a repository has it"
check test "$(parts)" == "grassfield-cast-helper offered,doubletake none,"
desc="the notices say what an AirPlay television is told, with a code or without"
says() { tr -s ' \n' ' ' <"$root/$1" | grep -qF "$2"; }
check says PRIVACY.md "With AirPlay, the television is told the name of your computer, whether or not it asks for a code;"
check says PRIVACY.fr.md "Avec AirPlay, le téléviseur reçoit le nom de votre ordinateur, qu'il demande un code ou non ;"
desc="one name for the output, in the shell and in grassfield-display-use"
check bash -c 'grep -q "NAME = \"GF-WIRELESS\"" "$1/shell/lib/WirelessOutput.js" && grep -q "WIRELESS = \"GF-WIRELESS\"" "$1/packaging/bin/grassfield-display-use"' _ "$root"
exit $fail
