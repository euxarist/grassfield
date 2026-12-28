#!/usr/bin/env bash
# Menu bar at rest, dark appearance, frozen clock, desktop with fixture icons: by day, as every capture, and once by night
# (menubar-night: the artwork, the bar's text over it and the Mist follow the phase).
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
at_rest() { [[ -z $(vs_ipc menubar openKind | tr -d '"[:space:]') ]] && vs_wallpaper_rests; }
vs_must "the desktop with nothing open" at_rest
vs_capture menubar
vs_phase night
vs_must "the desktop with nothing open" at_rest
vs_capture menubar-night
vs_phase day
