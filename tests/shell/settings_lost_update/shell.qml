pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.store

// The shell and the Settings app both write grassfield.json: each reads the file, puts its own keys in, and renames a new file over
// it. A change the other one wrote between that read and that rename was lost (stability audit 2026-12-30, ST-F08): the shell's
// rename put back what it had read. The shell's write now holds the lock both take on the file's folder while it checks that
// the file is still the one it read, then renames; a file that changed is read again and the change merged into it.
// 1. Another writer changes dock.autohide right after the shell's read for its own change of the appearance (a `head` in the
//    store's tool folder that reads, then writes as the Settings app does): both changes are in the file afterwards.
// 2. While another process holds the folder's lock, the shell's rename waits for it.
// Run by scripts/dev/test.sh: `qs -p tests/shell/settings_lost_update` (offscreen). Prints "settings-lost-update: PASS" and exits 0,
// or the failures and exits 1.
ShellRoot {
    id: root

    readonly property string dir: (Quickshell.env("GRASSFIELD_TEST_TMP") || "/tmp") + "/gf-settings-lost-" + Date.now() + "-" + Math.floor(Math.random() * 1e6)
    readonly property string path: dir + "/cfg/grassfield.json"
    property int phase: 0
    property var failures: []
    property bool seeded: false

    function check(name: string, ok: bool): void {
        if (!ok)
            failures.push(name);
    }

    // The file, the tool folder with its `head`, and what the other writer puts in the file: the file as it was read, with its own key.
    Process {
        running: true
        command: ["sh", "-c", 'mkdir -p "$1/cfg" "$1/bin" && printf "%s\\n" "$2" > "$1/cfg/grassfield.json" && printf "%s\\n" "$3" > "$1/other.json"'
            + ' && printf \'#!/bin/sh\\nPATH=/usr/bin:/bin head "$@"; rc=$?\\nif [ -e "%s/armed" ]; then rm -f "%s/armed"; cp "%s/other.json" "%s/cfg/.other.tmp" && mv -f "%s/cfg/.other.tmp" "%s/cfg/grassfield.json"; fi\\nexit $rc\\n\' "$1" "$1" "$1" "$1" "$1" "$1" > "$1/bin/head"'
            + ' && chmod +x "$1/bin/head"', "sh", root.dir, '{"version":1,"appearance":"light","dock":{"autohide":false}}', '{"version":1,"appearance":"light","dock":{"autohide":true}}']
        onRunningChanged: {
            if (!running)
                root.seeded = true;
        }
    }

    SettingsStore {
        id: store
        configDir: root.seeded ? root.dir + "/cfg" : ""
        toolDir: root.dir + "/bin"
        saveDelay: 10
        onSaved: {
            if (root.phase === 1) {
                root.phase = 2;
                readBack.running = true;
            } else if (root.phase === 3) {
                root.phase = 4;
                readBack.running = true;
            }
        }
    }

    // 1. the store is still: the next `head` (the read before the shell's write) is followed by the other writer's change
    Timer {
        interval: 600
        running: root.seeded
        onTriggered: {
            root.check("the seeded file is loaded", store.validRead && store.appearance === "light" && store.dockAutohide === false);
            arm.running = true;
        }
    }

    Process {
        id: arm
        command: ["touch", root.dir + "/armed"]
        onRunningChanged: {
            if (running || root.phase !== 0)
                return;
            root.phase = 1;
            store.setAppearance("dark");
            store.flush();
        }
    }

    // 2. a process holds the folder's lock for a while and leaves a mark when it lets go; the shell changes a key meanwhile
    Process {
        id: holder
        command: ["sh", "-c", 'flock "$1/cfg" sh -c \'touch "$1/holding"; sleep 1.5; touch "$1/released"\' sh "$1"', "sh", root.dir]
    }

    Timer {
        id: whileHeld
        interval: 500
        onTriggered: {
            root.phase = 3;
            store.setDockSize(70);
            store.flush();
        }
    }

    Process {
        id: readBack
        command: ["sh", "-c", 'cat "$1/cfg/grassfield.json"; printf "\\037"; ls -A "$1" "$1/cfg" | tr "\\n" " "', "sh", root.dir]
        stdout: StdioCollector {
            onStreamFinished: {
                const parts = text.split("\x1f");
                let doc = null;
                try {
                    doc = JSON.parse(parts[0]);
                } catch (e) {
                    doc = {};
                }
                const names = parts.length > 1 ? parts[1] : "";
                if (root.phase === 2) {
                    root.check("the shell's change is in the file (appearance " + doc.appearance + ")", doc.appearance === "dark");
                    root.check("the other writer's change is still in the file (dock.autohide " + (doc.dock ? doc.dock.autohide : "?") + ")", doc.dock !== undefined && doc.dock.autohide === true);
                    root.check("the other writer did write (" + names + ")", names.indexOf("armed") < 0);
                    root.check("no temporary file is left (" + names + ")", names.indexOf(".grassfield.json.") < 0);
                    holder.running = true;
                    whileHeld.start();
                    return;
                }
                root.check("the change made under the lock is in the file (dock.size " + (doc.dock ? doc.dock.size : "?") + ")", doc.dock !== undefined && doc.dock.size === 70 && doc.dock.autohide === true && doc.appearance === "dark");
                root.check("the lock was held when the shell changed the key (" + names + ")", names.indexOf("holding") >= 0);
                root.check("the shell's rename waited for the lock (" + names + ")", names.indexOf("released") >= 0);
                cleanup.running = true;
            }
        }
    }

    Process {
        id: cleanup
        command: ["rm", "-rf", root.dir]
        onRunningChanged: {
            if (running)
                return;
            if (root.failures.length === 0) {
                console.log("settings-lost-update: PASS");
                Qt.exit(0);
            } else {
                console.log("settings-lost-update: FAIL " + root.failures.join(", "));
                Qt.exit(1);
            }
        }
    }

    Timer {
        interval: 20000
        running: true
        onTriggered: {
            root.check("finished in time (stuck in phase " + root.phase + ")", false);
            cleanup.running = true;
        }
    }
}
