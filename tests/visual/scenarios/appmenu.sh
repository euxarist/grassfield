#!/usr/bin/env bash
# Application menu of the frontmost app (a foot window) open.
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
vs_foot 'Terminal' 60x16
vs_wait_clients 1
terminal() { "$VS_ROOT/scripts/nestctl" activewindow -j | jq -e '.class == "foot"'; }
vs_must "the terminal in front" terminal
vs_ipc menubar open app "$VS_OUTPUT"
vs_must "the app's menu" vs_popup_is app
vs_capture appmenu
