#!/usr/bin/env bash
# Pointer-driven checks of the visual-audit-3 surfaces: Settings (a pane click, Back, Forward, the hover on a row of the sidebar)
# and Files (the search circle expanding). Captures: audit-settings-pane, audit-settings-back, audit-settings-forward,
# audit-settings-hover, audit-files-search. The pane is General: it is the same on every computer.
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap 'a11y_stop; "$VS_ROOT/scripts/dev/nested-down.sh" >/dev/null 2>&1 || true' EXIT
a11y_session
vs_spawn "$VS_DEV/build/grassfield-settings"
vs_wait_clients 1
settings=$(vs_window_pid org.grassfield.Settings)
pane_is() { a11y_find "$settings" heading "$(vs_name "$1")" --wait 0; }
vs_must "Settings on Appearance" pane_is Appearance
vs_point "$settings" 'list item' "$(vs_name General)" click
vs_must "the General pane" pane_is General
vs_capture audit-settings-pane
vs_point "$settings" '(push )?button' "$(vs_name Back)" click
vs_must "Back: Appearance again" pane_is Appearance
vs_capture audit-settings-back
vs_point "$settings" '(push )?button' "$(vs_name Forward)" click
vs_must "Forward: General again" pane_is General
vs_capture audit-settings-forward
vs_point "$settings" 'list item' "$(vs_name Accessibility)"
VS_NOPARK=1 vs_capture audit-settings-hover
vs_reset
vs_spawn "$VS_DEV/build/grassfield-files" "$VS_FILES"
vs_wait_clients 1
files=$(vs_window_pid org.grassfield.Files)
vs_point "$files" 'text|entry' "$(vs_name Search)" click
vs_must "the search field with the keyboard" a11y_find "$files" 'text|entry' "$(vs_name Search)" --state focused --wait 0
vs_capture audit-files-search
