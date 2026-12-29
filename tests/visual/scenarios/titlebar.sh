#!/usr/bin/env bash
# Plugin titlebar of one foot window (needs compositor/build/grassfield-compositor.so).
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
# Without the plugin the window has none: that is no capture of a title bar.
drawn() { [[ $(vs_ipc capabilities status) == *"ready present"* ]]; }
vs_must "the compositor plugin, which draws the title bar" drawn
terminal() { "$VS_ROOT/scripts/nestctl" activewindow -j | jq -e '.class == "foot"'; }
vs_foot 'Terminal' 70x18
vs_wait_clients 1
vs_must "the terminal in front" terminal
vs_capture titlebar
