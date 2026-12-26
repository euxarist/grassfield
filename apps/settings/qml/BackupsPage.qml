pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Backups.js" as Backups

// General > Backups (owner decision Q-129, ADR-0104, docs/specs/backup.md): the last and the next backup of the home folder, Back Up
// Now, the pause, the recovery sheet, the places that receive the backups, what is left out, and Restore…. Everything is asked of
// grassfield-backup (SystemService.backup); the pane keeps nothing. Its state file is watched, and read again every few seconds
// while a run goes on. Main.qml opens the sheets.
SettingsPage {
    id: root

    required property var backend
    required property var system

    signal addRequested(bool connect)
    signal placeRequested(string id)
    signal sheetRequested
    signal exclusionsRequested
    signal restoreRequested
    signal snapshotsRequested
    signal setupRequested(string id)

    title: qsTr("Backups")
    headingDetail: qsTr("Your home folder is saved every hour, in the places you choose. The backups are encrypted: only this computer and your recovery sheet open them.")

    // `state`, parsed (Backups.parseState): null until it answered, or when it failed (stateError: its reason).
    property var backups: null
    property string stateError: ""
    // Why the last button pressed here did nothing.
    property string problem: ""
    readonly property bool installed: root.backend.backupTool !== false
    readonly property bool setUp: root.backups !== null && root.backups.places.length > 0
    readonly property bool busy: root.system.busy("backup.act")
    readonly property bool running: root.backups !== null && root.backups.running
    readonly property string stateFile: root.backend.grassfieldStateDir + "/backup.json"
    // The time the words are for: they are read again with every answer.
    property double now: Date.now()

    function refresh(): void {
        if (root.installed)
            root.system.backup("state", [], null, "backup.state");
    }

    function act(verb: string, args: var, request: var): void {
        root.problem = "";
        root.system.backup(verb, args, request, "backup.act");
    }

    function outlookText(): string {
        const b = root.backups;
        switch (Backups.outlook(b, root.now)) {
        case "sheet":
            return qsTr("Automatic backups start once the recovery sheet is saved.");
        case "off":
            return qsTr("Automatic backups are off.");
        case "paused":
            return qsTr("Paused until: %1").arg(root.words.when(b.pausedUntil));
        case "waiting":
            return root.words.reason(b.waiting);
        case "next":
            return qsTr("Next backup: %1").arg(root.words.when(b.next));
        }
        return "";
    }

    Component.onCompleted: {
        root.backend.watch(root.stateFile);
        root.refresh();
    }

    readonly property BackupWords words: BackupWords {}

    Connections {
        target: root.backend

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag === "backup.state") {
                const answer = Backups.parseAnswer(ok, output);
                root.now = Date.now();
                root.backups = Backups.parseState(answer);
                root.stateError = root.backups === null ? answer.reason ?? "failed" : "";
            } else if (tag.startsWith("backup.") && tag.endsWith(".act")) {
                const answer = Backups.parseAnswer(ok, output);
                if (tag === "backup.act" && !answer.ok)
                    root.problem = answer.reason;
                root.refresh();
            }
        }

        function onFileChanged(path: string): void {
            if (path === root.stateFile)
                root.refresh();
        }
    }

    // A run's progress is a file of the runtime directory that changes twice a second: read at the panes' own pace.
    Timer {
        interval: Tokens.settingsSystemRefreshMs
        repeat: true
        running: root.running && root.visible
        onTriggered: root.refresh()
    }

    ActiveAgain {
        onReturned: root.refresh()
    }

    // The computer runs from a snapshot (ADR-0105): the system is a read-only copy with a layer that ends with the session.
    StateMessage {
        objectName: "backupsFromSnapshot"
        visible: root.backend.runningSnapshot > 0
        width: parent.width
        glyph: "clock"
        text: qsTr("This computer runs from a snapshot")
        detail: qsTr("Changes to the system are not kept; your home folder is as usual. Restart to go back to the current system, or keep this one.")
        actionText: qsTr("Restore This System…")
        onActionTriggered: root.setupRequested("snapshot-restore")
    }

    StateMessage {
        visible: !root.installed || root.stateError !== ""
        width: parent.width
        glyph: "exclamationmark-triangle"
        text: qsTr("Backups aren’t available")
        detail: root.words.reason(root.installed ? root.stateError : "program")
    }

    StateMessage {
        objectName: "backupsEmpty"
        visible: root.installed && root.backups !== null && !root.setUp
        width: parent.width
        glyph: "drive-external"
        text: qsTr("No backups yet")
        detail: qsTr("Choose where to keep them: an external disk, a server or a folder. A deleted file, an older version or everything can then come back.")
        actionText: qsTr("Choose a Place…")
        onActionTriggered: root.addRequested(false)
    }

    SettingsGroup {
        visible: root.installed && root.backups !== null && !root.setUp

        SettingsRow {
            title: qsTr("Backups from another computer")
            Button {
                push: true
                text: qsTr("Use Existing Backups…")
                onClicked: root.addRequested(true)
            }
        }
    }

    SettingsGroup {
        objectName: "backupsStatus"
        visible: root.setUp

        SettingsRow {
            id: headline
            objectName: "backupsHeadline"
            title: {
                if (!root.setUp)
                    return "";
                switch (Backups.headline(root.backups)) {
                case "running":
                    return qsTr("Backing up");
                case "restoring":
                    return qsTr("Restoring");
                case "none":
                    return qsTr("No backup yet");
                }
                return qsTr("Last backup: %1").arg(root.words.when(root.backups.lastSuccess));
            }
            subtitle: !root.setUp ? "" : root.running ? root.words.phase(root.backups.progress) : root.outlookText()

            Button {
                objectName: "backupsNow"
                push: true
                enabled: !root.busy
                text: root.running ? qsTr("Stop") : qsTr("Back Up Now")
                onClicked: root.act(root.running ? "stop" : "now", [], null)
            }
        }

        SettingsRow {
            visible: root.running
            title: qsTr("Progress")
            wide: true
            ProgressBar {
                width: parent.width
                accessibleName: headline.title
                indeterminate: root.backups === null || root.backups.progress === null || root.backups.progress.fraction < 0
                value: indeterminate ? 0 : root.backups.progress.fraction
            }
        }

        SettingsRow {
            title: qsTr("Back up automatically")
            subtitle: qsTr("Every hour, except on a low battery")
            Switch {
                objectName: "backupsAutomatic"
                accessibleName: qsTr("Back up automatically")
                enabled: !root.busy
                checked: root.backups !== null && root.backups.automatic
                onToggled: root.act("set", [], {automatic: checked})
            }
        }

        SettingsRow {
            visible: root.setUp && root.backups.automatic
            readonly property bool paused: root.setUp && root.backups.pausedUntil > root.now
            title: paused ? qsTr("Paused until: %1").arg(root.words.when(root.backups.pausedUntil)) : qsTr("Pause automatic backups")
            Button {
                objectName: "backupsPause"
                push: true
                enabled: !root.busy
                text: parent && root.setUp && root.backups.pausedUntil > root.now ? qsTr("Resume") : qsTr("Pause for a Day")
                onClicked: root.act("set", [], {pauseHours: root.backups.pausedUntil > root.now ? 0 : 24})
            }
        }

        SettingsRow {
            objectName: "backupsSheet"
            title: qsTr("Recovery sheet")
            subtitle: root.setUp && root.backups.sheet ? qsTr("Saved. Without it and without this computer, nobody can open the backups.")
                : qsTr("Not saved yet. Without it, the loss of this computer is the loss of the backups.")
            Button {
                push: true
                enabled: !root.busy
                text: root.setUp && root.backups.sheet ? qsTr("Save Again…") : qsTr("Save…")
                onClicked: root.sheetRequested()
            }
        }
    }

    StateMessage {
        visible: root.problem !== ""
        x: Tokens.spacingMd
        width: parent ? parent.width - 2 * Tokens.spacingMd : implicitWidth
        leading: true
        alert: true
        text: root.words.reason(root.problem)
    }

    SettingsGroup {
        visible: root.setUp
        caption: qsTr("Places")
        footnote: root.setUp && Backups.onlyOnSameDisk(root.backups) ? qsTr("The backups are on the same disk as your files: they bring a file back, but would be lost with the disk. Add another place.")
            : qsTr("The first folder or disk that is connected gets each backup. The other places get a copy when they can be reached.")

        Repeater {
            model: root.setUp ? root.backups.places : []

            SettingsRow {
                id: placeRow
                required property var modelData
                objectName: "backupsPlace"
                title: placeRow.modelData.name
                subtitle: root.words.status(placeRow.modelData)
                accessibleDetail: placeRow.subtitle
                symbol: root.words.symbol(placeRow.modelData.kind)
                navigation: true
                onClicked: root.placeRequested(placeRow.modelData.id)
            }
        }

        SettingsRow {
            Row {
                spacing: Tokens.spacingSm
                Button {
                    push: true
                    enabled: !root.busy
                    text: qsTr("Use Existing Backups…")
                    onClicked: root.addRequested(true)
                }
                Button {
                    push: true
                    enabled: !root.busy
                    text: qsTr("Add a Place…")
                    onClicked: root.addRequested(false)
                }
            }
        }
    }

    SettingsGroup {
        visible: root.setUp
        footnote: qsTr("For one file or one folder, use Files: Previous Versions… in its menu.")

        SettingsRow {
            navigation: true
            title: qsTr("Folders left out")
            symbol: "folder"
            valueText: root.setUp && root.backups.excludes.length > 0 ? String(root.backups.excludes.length) : qsTr("None")
            onClicked: root.exclusionsRequested()
        }
        SettingsRow {
            navigation: true
            title: qsTr("Restore…")
            symbol: "rotate-left"
            subtitle: {
                const last = root.setUp ? root.backups.lastRestore : null;
                if (last === null)
                    return "";
                if (last.reason !== "")
                    return qsTr("The last restore did not finish. %1").arg(root.words.reason(last.reason));
                return qsTr("Last restore: %1").arg(root.words.when(last.time));
            }
            enabled: !root.running
            onClicked: root.restoreRequested()
        }
    }

    SettingsGroup {
        objectName: "backupsSnapshots"
        visible: root.backend.snapshotTool === true
        footnote: qsTr("Snapshots keep the system as it was before an update, on this same disk. They hold none of your files and are not a backup.")

        SettingsRow {
            navigation: true
            title: qsTr("System Snapshots…")
            symbol: "clock"
            onClicked: root.snapshotsRequested()
        }
    }

    DevNote {
        system: root.system
    }
}
