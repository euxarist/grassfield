#!/usr/bin/env bash
# An update installed under a running session does not hand a widget of the new tree to the older shell (stability audit of
# 2026-12-30, ST-L08). The real widget registry (shell/widgets/Registry.qml and Registry.js) runs offscreen over stand-in
# widget files; once it holds them (keep()), every file is replaced as a package manager does (a new file renamed over the old
# one), and a Loader then loads a widget by the registry's URL:
#   - the widget, the type it uses and its script are the ones the shell started with;
#   - the control, a file the registry does not hold, is read from the new tree (what the widgets were before keep()).
# Also verified here, on the installed Quickshell: a LazyLoader's `source` (the safe mode notice, the idle dim, Draw on Screen:
# the three places the audit named) is compiled when the shell starts, so those were never read late.
# Plain shell test (headless): PASS/FAIL lines, exit non-zero on failure. SKIP without Quickshell.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
unset QT_QPA_PLATFORMTHEME
command -v qs >/dev/null || { echo "SKIP: widgets_late_load: Quickshell (qs) is not installed"; exit 0; }
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/widgets-late-load.XXXXXX")
shell=""
trap '[[ -n $shell ]] && kill "$shell" 2>/dev/null; rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: widgets_late_load $desc"; else echo "FAIL: widgets_late_load $desc"; fail=1; fi; }

cfg=$tmp/cfg
mkdir -p "$cfg/widgets" "$tmp/rt" "$tmp/cache"
chmod 700 "$tmp/rt" "$tmp/cache"
cp shell/widgets/Registry.qml shell/widgets/Registry.js "$cfg/widgets/"
mapfile -t widgets < <(sed -n 's/^ *return Qt\.resolvedUrl("\(builtin\/[a-z]*\/[A-Za-z]*\.qml\)").*$/\1/p' shell/widgets/Registry.qml)
desc="the registry names its widgets' files (${#widgets[@]})"
check test "${#widgets[@]}" -ge 6
desc="keep() names each of them, and no other"
check test "$(sed -n 's/^ *made = Qt\.createComponent(Qt\.resolvedUrl("\([^"]*\)"));$/\1/p' shell/widgets/Registry.qml | sort)" = "$(printf '%s\n' "${widgets[@]}" | sort)"

# Every file of the tree at one version: each widget uses a type of the shell (Part, beside the registry) and a script of its
# folder (part.js); the control has its script only (the type is compiled once for all, with the first file that uses it).
tree() { # <version>
  local w dir
  printf 'import QtQuick\nQtObject { readonly property string version: "%s" }\n' "$1" >"$cfg/widgets/Part.new"
  mv -f "$cfg/widgets/Part.new" "$cfg/widgets/Part.qml"
  for w in "${widgets[@]}" builtin/cold/Cold.qml; do
    dir=$cfg/widgets/${w%/*}
    mkdir -p "$dir"
    printf 'function version() { return "%s"; }\n' "$1" >"$dir/part.new"
    if [[ $w == builtin/cold/Cold.qml ]]; then
      printf 'import QtQuick\nimport "part.js" as Script\nItem { readonly property string seen: "%s " + Script.version() }\n' "$1" >"$dir/Widget.new"
    else
      printf 'import QtQuick\nimport qs.widgets\nimport "part.js" as Script\nItem {\n    readonly property string seen: "%s " + part.version + " " + Script.version()\n    Part { id: part }\n}\n' "$1" >"$dir/Widget.new"
    fi
    mv -f "$dir/part.new" "$dir/part.js"; mv -f "$dir/Widget.new" "$cfg/widgets/$w"
  done
  printf 'import QtQuick\nItem { readonly property string seen: "%s" }\n' "$1" >"$cfg/Lazy.new"
  mv -f "$cfg/Lazy.new" "$cfg/Lazy.qml"
}
tree old

cat >"$cfg/shell.qml" <<'QML'
import QtQuick
import Quickshell
import qs.widgets

ShellRoot {
    id: root
    settings.watchFiles: false
    property bool told: false

    Component.onCompleted: Registry.keep()
    // Held: every component compiled (or refused). Then the test replaces the files, and the loads below come after it.
    Timer {
        interval: 100
        repeat: true
        running: !root.told
        onTriggered: {
            if (Registry.kept.length === 0 || Registry.keeper.running || Registry.kept.some(c => c.status === Component.Loading))
                return;
            root.told = true;
            console.log("late-load: HELD " + Registry.kept.length + " ready " + Registry.kept.filter(c => c.status === Component.Ready).length);
            later.start();
        }
    }
    LazyLoader {
        id: lazy
        source: Qt.resolvedUrl("Lazy.qml")
    }
    Loader {
        id: widget
    }
    Loader {
        id: cold
    }
    Timer {
        id: later
        interval: 3000
        onTriggered: {
            widget.source = Registry.source("clock");
            cold.source = Qt.resolvedUrl("widgets/builtin/cold/Cold.qml");
            lazy.active = true;
            console.log("late-load: WIDGET " + (widget.item ? widget.item.seen : "none"));
            console.log("late-load: COLD " + (cold.item ? cold.item.seen : "none"));
            console.log("late-load: LAZY " + (lazy.item ? lazy.item.seen : "none"));
            Qt.quit();
        }
    }
}
QML

env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u DBUS_SESSION_BUS_ADDRESS XDG_RUNTIME_DIR="$tmp/rt" XDG_CACHE_HOME="$tmp/cache" \
  QT_QPA_PLATFORM=offscreen timeout 60 qs -p "$cfg" --no-color >"$tmp/log" 2>&1 &
shell=$!
for _ in $(seq 300); do grep -q 'late-load: HELD' "$tmp/log" 2>/dev/null && break; kill -0 "$shell" 2>/dev/null || break; sleep 0.1; done
tree new
wait "$shell"; shell=""
said() { sed -n "s/^.*late-load: $1 \(.*\)$/\1/p" "$tmp/log" | head -n 1; }

desc="the registry holds every widget, compiled, before anything is replaced ($(said HELD))"
check test "$(said HELD)" = "${#widgets[@]} ready ${#widgets[@]}"
desc="a widget first loaded after the update is the one the shell started with, its type and its script too ($(said WIDGET))"
check test "$(said WIDGET)" = "old old old"
desc="the control: a file nobody holds is read from the new tree ($(said COLD))"
check test "$(said COLD)" = "new new"
desc="a LazyLoader's source was compiled at the start: the three places the audit named were never read late ($(said LAZY))"
check test "$(said LAZY)" = "old"
desc="the shell holds the widgets from its start: the store of the widgets, created with the desktop, asks for it"
check bash -c 'grep -q "^        Registry.keep();$" shell/widgets/Widgets.qml && grep -q "^    DesktopWidgets {}$" shell/shell.qml && grep -q "Widgets\.gridFor(modelData)" shell/desktop/DesktopWidgets.qml'
desc="the three late surfaces are still LazyLoaders by their file"
check bash -c 'grep -A3 "LazyLoader {" shell/security/safemode/SafeMode.qml | grep -q "source: Qt.resolvedUrl(\"SafeModeNotice.qml\")" && grep -A3 "LazyLoader {" shell/security/idle/Idle.qml | grep -q "source: Qt.resolvedUrl(\"IdleDim.qml\")" && grep -A3 "LazyLoader {" shell/capture/Capture.qml | grep -q "source: Qt.resolvedUrl(\"CaptureDraw.qml\")"'
((fail)) && tail -n 15 "$tmp/log"
exit $fail
