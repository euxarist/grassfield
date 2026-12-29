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
    signal keepYearRequested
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
    // How the last restore ended (Backups.parseState), null for none or while something runs; and whether its missing items are listed.
    readonly property var lastRestore: root.setUp && !root.running ? root.backups.lastRestore : null
    property bool showMissed: false
    readonly property string repairTag: "backup.repair.act"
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
                // The damaged settings are put aside: the places come back with their recovery sheet.
                if (tag === root.repairTag && answer.ok)
                    root.addRequested(true);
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

    SnapshotNote {
        width: parent.width
        backend: root.backend
        onSetupRequested: id => root.setupRequested(id)
    }

    StateMessage {
        objectName: "backupsUnavailable"
        // Its settings are damaged: never a dead end, as with Settings' own file.
        readonly property bool damaged: root.installed && root.stateError === "state"
        visible: !root.installed || root.stateError !== ""
        width: parent.width
        glyph: "exclamationmark-triangle"
        text: qsTr("Backups aren’t available")
        detail: root.words.reason(root.installed ? root.stateError : "program")
            + (damaged ? " " + qsTr("The backups themselves are still in their places: set these up again with your recovery sheet, then choose again the folders to leave out, and whether backups are automatic. The damaged file is kept.") : "")
        actionText: damaged && !root.system.busy(root.repairTag) ? qsTr("Set Up Again…") : ""
        onActionTriggered: root.system.backup("repair", [], null, root.repairTag)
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
                case "damaged":
                    return qsTr("Damaged data found in “%1”").arg(Backups.damagedPlace(root.backups).name);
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
                onClicked: {
                    if (!root.running && Backups.waitsForSheet(root.backups))
                        root.sheetRequested(); // nothing would be saved
                    else
                        root.act(root.running ? "stop" : "now", [], null);
                }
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
            title: qsTr("Keep")
            subtitle: root.setUp && root.backups.keep === "all" ? qsTr("Back to one year, the older backups go at the next one.")
                : qsTr("Every backup of the last day, then one a day, a week and a month.")
            ComboBox {
                objectName: "backupsKeep"
                inline: true
                accessibleName: qsTr("Keep")
                enabled: !root.busy
                model: [{id: "year", text: qsTr("One year")}, {id: "all", text: qsTr("Everything, until the space runs out")}]
                value: root.setUp ? root.backups.keep : "year"
                onPicked: id => {
                    if (id === "year" && root.backups.keep === "all")
                        root.keepYearRequested(); // years of backups go: asked first
                    else
                        root.act("set", [], {keep: id});
                }
            }
        }

        SettingsRow {
            objectName: "backupsSheet"
            title: qsTr("Recovery sheet")
            subtitle: !root.setUp || !root.backups.sheet ? qsTr("Not saved yet. Without it, the loss of this computer is the loss of the backups.")
                // First: what is told next is about the one that is saved again.
                : root.backups.sheetOlder ? qsTr("Saved before one of the places, or this computer, was set up. It still opens the backups: save it again to have all that it says up to date.")
                : root.backups.sheetHere !== "" && root.backups.sheetSpare ? qsTr("Saved elsewhere, and still on this computer, in “%1”: whoever reads your files would have the key. Delete it here.").arg(Backups.shortPath(root.backups.sheetHere, root.backups.home))
                : root.backups.sheetHere !== "" && root.backups.sheetAway ? qsTr("Saved elsewhere. Another sheet, on this computer in “%1”, may open other backups: keep it, and copy it elsewhere too.").arg(Backups.shortPath(root.backups.sheetHere, root.backups.home))
                : root.backups.sheetHere !== "" ? qsTr("Saved on this computer, in “%1”: it would be lost with your files. Copy it elsewhere, then delete it here.").arg(Backups.shortPath(root.backups.sheetHere, root.backups.home))
                : qsTr("Saved. Without it and without this computer, nobody can open the backups.")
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
            objectName: "backupsLeftOut"
            subtitle: root.setUp && root.backups.mounts.length > 0 ? qsTr("On another disk or volume, so not saved: %1").arg(root.backups.mounts.map(p => Backups.shortPath(p, root.backups.home)).join(", ")) : ""
            valueText: root.setUp && root.backups.excludes.length + root.backups.mounts.length > 0 ? String(root.backups.excludes.length + root.backups.mounts.length) : qsTr("None")
            onClicked: root.exclusionsRequested()
        }
        SettingsRow {
            navigation: true
            title: qsTr("Restore…")
            symbol: "rotate-left"
            subtitle: root.lastRestore === null ? "" : root.words.restored(root.lastRestore)
            enabled: !root.running
            onClicked: root.restoreRequested()
        }
        SettingsRow {
            objectName: "backupsMissed"
            visible: root.lastRestore !== null && root.lastRestore.missed > 0
            title: root.lastRestore === null ? "" : qsTr("%n items did not come back", "", root.lastRestore.missed)
            subtitle: {
                if (root.lastRestore === null)
                    return "";
                const why = qsTr("They could not be read from the backup, or something else is in their place now. What is there was left as it is.");
                if (!root.showMissed)
                    return why;
                const more = root.lastRestore.missed - root.lastRestore.missedNames.length;
                return [why].concat(root.lastRestore.missedNames).concat(more > 0 ? [qsTr("and %n more", "", more)] : []).join("\n");
            }
            Button {
                push: true
                text: root.showMissed ? qsTr("Hide") : qsTr("Show")
                Accessible.name: root.showMissed ? qsTr("Hide the items that did not come back") : qsTr("Show the items that did not come back")
                onClicked: root.showMissed = !root.showMissed
            }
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
