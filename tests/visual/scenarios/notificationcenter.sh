#!/usr/bin/env bash
# The Feed with three test notifications (private bus).
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
feed_has() { [[ " $(vs_ipc notifications status) " == *" $1 "* ]]; }
vs_notify
vs_must "three notifications" feed_has history=3
vs_ipc notifications toggleCenter
vs_must "The Feed" feed_has center=true
vs_capture notificationcenter
