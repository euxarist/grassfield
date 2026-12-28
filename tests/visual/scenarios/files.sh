#!/usr/bin/env bash
# Files app on the sandbox folder.
source "$(dirname "$0")/../lib.sh"
source "$(dirname "$0")/../a11y-lib.sh"
trap a11y_stop EXIT
a11y_session
vs_spawn "$VS_DEV/build/grassfield-files" "$VS_FILES"
vs_wait_clients 1
vs_must "the folder's files" a11y_find "$(vs_window_pid org.grassfield.Files)" 'list item' '^table\.csv$' --wait 0
vs_sleep 2
vs_capture files
