#!/usr/bin/env bash
# Settings app, Appearance page.
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap a11y_stop EXIT
a11y_session
vs_spawn "$VS_DEV/build/grassfield-settings"
vs_wait_clients 1
vs_must "Settings on Appearance" a11y_find "$(vs_window_pid org.grassfield.Settings)" heading "$(vs_name Appearance)" --wait 0
vs_sleep 1
vs_capture settings
