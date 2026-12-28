#!/usr/bin/env bash
# The In Progress capsule at a moment (ADR-0074, owner decision Q-51; docs/specs/menubar.md "The In Progress capsule"): a test
# transfer of the dev session (IPC menubar ongoingTest, as if Files had published it) reaches 1 and ends; its "done" moment hangs
# its capsule under its item for ongoing.momentMs (4 s), captured within it. Dark appearance, Reduce Motion (the capsule fades in
# within motion.reducedMax), frozen clock. Also the D1b capture of the capsule (docs/testing/d1-protocol.md, capture 4).
source "$(dirname "$0")/../lib.sh"
vs_session
vs_reset
title="Copying 3 items to “Docs”"
vs_ipc menubar ongoingTest transfer "$title" 0.6 >/dev/null
vs_sleep 1
vs_ipc menubar ongoingTest transfer "$title" 1 >/dev/null
vs_ipc menubar ongoingTestEnd >/dev/null
vs_sleep 0.3
# The moment is out and its capsule hangs under the bar: ongoing.capsuleGap under the 24 px bar, ongoing.capsuleHeight tall, its
# leading edge under its item's (or shifted to stay on screen): itemX is rounded to a logical pixel, the capsule to one of the display's.
read -r width _ scale <<<"$(vs_output)"
capsule() {
  vs_ipc menubar capsuleState "$VS_OUTPUT" | jq -e --argjson width "$width" --argjson scale "$scale" '
    .moment.outcome == "done" and .visible == true and .y == 28 and .h == 36 and .w <= 300
    and .w >= .itemW and (((.x - .itemX) | fabs) <= 0.5 / $scale + 0.5 or .x + .w >= $width - 20)'
}
VS_MUST=2 vs_must "the capsule at its moment" capsule
VS_SETTLE=0.5 vs_capture ongoing-capsule
