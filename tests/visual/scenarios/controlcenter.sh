#!/usr/bin/env bash
# Control Center open.
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
vs_ipc menubar open controlcenter "$VS_OUTPUT"
vs_must "Quick Settings" vs_popup_is controlcenter
vs_capture controlcenter
