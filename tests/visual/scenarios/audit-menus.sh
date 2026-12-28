#!/usr/bin/env bash
# In-app popup material (menus, combo popups) in Settings and Files: the popups keep the shell's material, not the window colour
# (Appearance.windowSurface changes the window's own roles only). Run it with VISUAL_APPEARANCE=dark for the dark pair (lib.sh).
# Captures: audit-lock-page, audit-menu-settings (a combo popup of the Lock Screen pane), audit-menu-files (a folder's context menu).
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap 'a11y_stop; "$VS_ROOT/scripts/dev/nested-down.sh" >/dev/null 2>&1 || true' EXIT
a11y_session
vs_spawn "$VS_DEV/build/grassfield-settings" --section=lock
vs_wait_clients 1
settings=$(vs_window_pid org.grassfield.Settings)
vs_must "the Lock Screen pane" a11y_find "$settings" heading "$(vs_name 'Lock Screen')" --wait 0
vs_capture audit-lock-page
vs_point "$settings" 'combo box' "$(vs_name 'Turn display off when inactive')" click
vs_must "its popup" a11y_find "$settings" 'list item|menu item|radio menu item' "$(vs_name Never)" --wait 0
VS_NOPARK=1 vs_capture audit-menu-settings
vs_reset
vs_spawn "$VS_DEV/build/grassfield-files" "$VS_FILES"
vs_wait_clients 1
files=$(vs_window_pid org.grassfield.Files)
vs_point "$files" 'list item' '^Documents$' rclick
vs_must "the folder's menu" a11y_find "$files" 'menu item' "$(vs_name Open)" --wait 0
VS_NOPARK=1 vs_capture audit-menu-files
