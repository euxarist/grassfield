#!/usr/bin/env bash
# System menu (first item of the menu bar) open.
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
vs_ipc menubar open system "$VS_OUTPUT"
vs_must "the Grassfield menu" vs_popup_is system
vs_capture systemmenu
