pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.notifications
import qs.search
import qs.services

// A command that runs by itself while Search is not there (docs/specs/keep.md section 4): shell.qml destroys Search a while after its last use, and builds none at login. The file is made
// after the start, by another program. Prints "search-keep: PASS" or the failures (tests/shell/search_keep.sh).
ShellRoot {
    id: root

    property int ticks: 0
    property bool looked: false
    // Wednesday 30 December 2026, 08:30.
    readonly property double morning: new Date(2026, 11, 30, 8, 30).getTime()

    function finish(failure: string): void {
        console.log(failure === "" ? "search-keep: PASS" : "search-keep: FAIL " + failure);
        Qt.exit(failure === "" ? 0 : 1);
    }

    ByItself {
        id: automatic
    }

    Process {
        id: other
        command: ["sh", "-c", "printf '%s' '{\"v\": 1, \"kept\": [{\"id\": \"kept.a\", \"name\": \"Evening\", \"when\": {\"at\": \"08:30\", \"days\": [3]}, \"steps\": [{\"action\": \"appearance\", \"value\": \"dark\"}]}]}' >\"$GRASSFIELD_CONFIG_HOME/commands.json\""]
    }

    Component.onCompleted: Settings.setAppearance("light")

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            if (++root.ticks > 500)
                root.finish("waited in vain: " + JSON.stringify([automatic.kept, automatic.held, Settings.dark, OwnCommands.store.status]));
            else if (OwnCommands.store.status === "ok" && !Settings.dark && !other.running && automatic.kept.length === 0)
                other.running = true;
            else if (automatic.timed.length === 1 && !root.looked) {
                root.looked = true;
                automatic.last = root.morning - 60000;
                automatic.look(root.morning + 50);
            } else if (root.looked && Settings.dark && Notifications.history.some(n => n.summary === "“Evening” ran by itself"))
                root.finish(automatic.held === "minute" ? "" : "the minute is not held");
        }
    }
}
