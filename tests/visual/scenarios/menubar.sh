#!/usr/bin/env bash
# Menu bar at rest, dark appearance, frozen clock, desktop with fixture icons: by day, as every capture, and once by night
# (menubar-night: the artwork, the bar's text over it and the Mist follow the phase).
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap a11y_stop EXIT
a11y_session
at_rest() {
  [[ -z $(vs_ipc menubar openKind | tr -d '"[:space:]') ]] && a11y_find "$(vs_shell_pid)" 'list item' '^Report\.md$' --wait 0
}
vs_must "the desktop with its icons and nothing open" at_rest
vs_capture menubar
vs_phase night
vs_must "the desktop with its icons and nothing open" at_rest
vs_capture menubar-night
vs_phase day
