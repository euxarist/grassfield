#!/usr/bin/env bash
# Apps panel, page 1.
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap a11y_stop EXIT
a11y_session
vs_ipc apps open
vs_must "Apps" a11y_find "$(vs_shell_pid)" panel "$(vs_name Apps)" --wait 0
vs_sleep 1
vs_capture apps
