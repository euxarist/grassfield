#!/usr/bin/env bash
# Quick Settings with the Wi-Fi module opened (detail module in place of the grid).
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap a11y_stop EXIT
a11y_session
vs_ipc menubar open controlcenter "$VS_OUTPUT"
vs_must "Quick Settings" vs_popup_is controlcenter
shell=$(vs_shell_pid)
# The text of the Wi-Fi capsule opens the detail module (the icon disk toggles Wi-Fi: never clicked).
vs_point "$shell" label "$(vs_name Wi-Fi)" click
vs_must "the Wi-Fi detail" a11y_find "$shell" heading "$(vs_name Wi-Fi)" --wait 0
vs_capture controlcenter-detail
