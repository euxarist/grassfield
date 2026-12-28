#!/usr/bin/env bash
# Search with a fixed query.
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
vs_ipc search open files
found() { vs_ipc search status | jq -e '(if type == "string" then fromjson else . end) | .open and .query == "files" and ([.groups[].items[]] | length > 0)'; }
vs_must "the answers for files" found
vs_sleep 1.5
vs_capture search
