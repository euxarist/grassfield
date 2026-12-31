#!/usr/bin/env bash
# The shell's processes that later work waits for end by themselves (stability audit ST-C07): each of the command lines
# the audit named is started under coreutils' `timeout`, by the wrapper its service's logic gives it or in place. What the
# wrappers do to a tool that hangs or floods is run in tests/shell/tool_bounds and tests/shell/settings_bounds; this test
# reads the wiring, so a command line that loses its bound fails here. No shell is started.
# Prints PASS/FAIL, exits non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
exec python3 -I -B - <<'PY'
import re
import sys

# (file, what the bounded command line looks like, how many of them, what it is)
WANTED = [
    ("shell/shell.qml", r'command: \["timeout", "-k", "1", "20", root\.extensionTool, "--status"\]', 1, "the window extension's status"),
    ("shell/store/SettingsStore.qml", r'(?:diskRead|loader)\.command = root\.readCommand\(\);', 2, "the two reads of the settings"),
    ("shell/store/SettingsStore.qml", r'return \["timeout", String\(root\.readLimit\), "sh", "-c", root\.readScript,', 1, "what bounds them"),
    ("shell/store/SettingsStore.qml", r'probe\.command = \["timeout", "-k", "1", "5", "sh", "-c", root\.signatureScript,', 1, "the poll of the settings file"),
    ("shell/services/AgentUsage.qml", r'updateProcess\.command = Apps\.helperScoped\(Logic\.updateCommand\(', 1, "the agents' updater"),
    ("shell/services/AppEnergy.qml", r'(?:roundProc\.command = |wakeProc\.command = |^\s*command: )Logic\.bounded\(Logic\.(?:round|wake|reset)Args\(', 3, "App Energy's three helpers"),
    ("shell/platform/ConfigErrors.qml", r'command: Logic\.bounded\(root\.queryCommand\)', 1, "the compositor's configuration errors"),
    ("shell/services/DisplayArrival.qml", r'command: \["timeout", "-k", "1", "10", "sh", "-c", "umask 077; mkdir', 1, "the folder of the displays seen"),
    ("shell/services/SoftwareUpdate.qml", r'command: \["timeout", "-k", "1", "10", "sh", "-c", "umask 077; mkdir', 2, "the folders of the update state and of its runs"),
    ("shell/services/WallpaperState.qml", r'command: \["timeout", "-k", "1", "10", (?:"test", "-x"|"mkdir", "-p")', 2, "the wallpaper tool's check and its folder"),
    ("shell/services/RecentItems.qml", r'command: \["timeout", "-k", "1", "10", "sh", "-c", "umask 077; mkdir', 1, "the folder of the recent items"),
    ("shell/services/RecentItems.qml", r'command: Files\.recentCommand\(', 1, "the recent documents of the menu"),
    ("shell/search/Search.qml", r'command: Files\.recentCommand\(', 1, "the recent documents of Search"),
    ("shell/search/Files.js", r'return \["timeout", "-k", "1", "5", "python3", "-I", script,', 1, "what bounds them"),
]
failed = 0
for path, pattern, count, what in WANTED:
    with open(path, encoding="utf-8") as f:
        found = len(re.findall(pattern, f.read(), re.M))
    ok = found == count
    failed += not ok
    print(f"{'PASS' if ok else 'FAIL'}: process_bounds: {what} ({path}): {found} bounded, {count} wanted")
sys.exit(1 if failed else 0)
PY
