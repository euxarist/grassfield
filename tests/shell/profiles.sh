#!/usr/bin/env bash
# Profiles and work groups (docs/specs/profiles.md) under the real Quickshell, offscreen: tests/shell/profiles.d/harness.qml on a staged shell
# whose services/Profiles and services/WorkGroups read the camera, the network, the windows, the desktops and the apps from the harness
# (services/TestDesk.qml), with short waits. The settings are the real ones, in a scratch folder
# (`change` stands for the Settings app writing one). A dev session: no compositor, no app
# started. Prints PASS or FAIL; exits non-zero on failure.
export STAGE_SED='/^\/\/ (Profiles|Windows by work group) \(cahier/,$ {
s/(Compositor|Screens|InputUse|Connectivity|WindowSets)\./TestDesk./g
s/target: Compositor$/target: TestDesk/
s/Apps\.lookup/TestDesk.lookup/g
s/Tokens\.profileCamera(On|Off)Ms/200/g
s/Tokens\.workGroupTurnMs/40/
s/Tokens\.workGroupEmptyMs/300/
}
s/^    SettingsStore \{$/    function change(path: string, value: var): void { store.change(path, value); }\n    SettingsStore {/'
exec "$(dirname "$0")/panel_stub.d/run.sh" profiles services
