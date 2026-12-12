#!/usr/bin/env bash
# The real menu bar offscreen and its In Progress capsule (ADR-0074, owner decision Q-51; docs/specs/menubar.md "The In Progress
# capsule"): tests/shell/menubar_capsule.d/harness.qml on a staged shell whose menubar module has a PanelWindow stand-in. Test
# activities go through MenuBridge's own path (receiveOngoing, receiveOngoingEnd), as the bridge's lines do. Prints PASS or
# FAIL; exits non-zero on failure. The bars (MenuBar's Variants) are exposed to the harness as `barInstances`.
export STAGE_SED='s/^    property bool searchActive: false$/    readonly property var barInstances: bars.instances\n&/'
exec "$(dirname "$0")/panel_stub.d/run.sh" menubar_capsule menubar
