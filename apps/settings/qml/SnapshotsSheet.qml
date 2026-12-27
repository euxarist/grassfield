pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Backups.js" as Backups
import "Snapshots.js" as Snapshots

// Backups > System Snapshots… (owner decision Q-130, ADR-0105): the snapshots Omarchy keeps of the system, a new one, and the start
// from one, which another sheet confirms. Reading the list already needs an administrator's password, so it waits for a button.
Sheet {
    id: root

    required property var system
    readonly property string tag: "snapshots.act"
    readonly property bool busy: root.system.busy(root.tag)
    // The list (Snapshots.parse); null until it was asked for.
    property var kept: null
    property string verb: ""
    readonly property bool creating: root.busy && root.verb === "create"

    signal startRequested(var item)

    title: qsTr("System Snapshots")
    message: qsTr("Omarchy keeps the system as it was before the last updates. Your files are not in it: they stay as they are when the system goes back.")
    confirmText: qsTr("Done")
    showCancel: false

    function openSheet(): void {
        root.kept = null;
        root.open();
    }

    function ask(verb: string): void {
        root.errorText = "";
        root.verb = verb;
        if (!root.system.snapshots(verb, 0, root.tag))
            root.errorText = root.system.dev ? qsTr("Not applied in a dev session.") : words.snapshotReason("");
    }

    BackupWords {
        id: words
    }

    Connections {
        target: root.system.backend
        enabled: root.shown

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag !== root.tag)
                return;
            const answer = Backups.parseAnswer(ok, output);
            const kept = Snapshots.parse(answer);
            if (kept !== null)
                root.kept = kept;
            else if (answer.ok && root.verb === "cancel" && root.kept !== null)
                root.kept = Object.assign({}, root.kept, {armed: 0});
            else if (answer.reason !== "cancelled")
                root.errorText = words.snapshotReason(answer.reason ?? "");
        }
    }

    bodyComponent: Component {
        Column {
            spacing: Tokens.spacingMd

            SettingsGroup {
                SettingsRow {
                    title: qsTr("New snapshot")
                    subtitle: root.creating ? qsTr("Making it. This can take a minute.") : qsTr("Only the most recent ones are kept: the oldest leaves.")
                    Spinner {
                        visible: root.creating
                    }
                    Button {
                        objectName: "snapshotsCreate"
                        visible: !root.creating
                        push: true
                        enabled: !root.busy
                        text: qsTr("Create…")
                        onClicked: root.ask("create")
                    }
                }
                SettingsRow {
                    visible: root.kept === null
                    title: qsTr("Snapshots kept")
                    subtitle: qsTr("An administrator’s password is needed to see them.")
                    Button {
                        objectName: "snapshotsShow"
                        push: true
                        enabled: !root.busy
                        text: qsTr("Show…")
                        onClicked: root.ask("list")
                    }
                }
            }

            SettingsGroup {
                visible: root.kept !== null
                caption: qsTr("Snapshots kept")
                footnote: root.kept === null || root.kept.list.length === 0 ? "" : root.kept.starter === "limine" ? qsTr("To start from one, restart the computer and choose it in the start-up menu.")
                    : root.kept.starter === "" ? qsTr("This computer cannot start from a snapshot.") : ""

                EmptyListRow {
                    visible: root.kept !== null && root.kept.list.length === 0
                    text: qsTr("No snapshot yet")
                }

                Repeater {
                    model: root.kept !== null ? root.kept.list : []

                    SettingsRow {
                        id: snapshotRow
                        required property var modelData
                        readonly property bool running: root.system.backend.runningSnapshot === snapshotRow.modelData.number
                        // Prepared, and the computer has not restarted since.
                        readonly property bool armed: root.kept !== null && root.kept.armed === snapshotRow.modelData.number
                        objectName: "snapshotRow"
                        title: snapshotRow.modelData.time > 0 ? words.whenAlone(snapshotRow.modelData.time) : qsTr("Snapshot %1").arg(snapshotRow.modelData.number)
                        subtitle: words.origin(snapshotRow.modelData.origin)
                        valueText: snapshotRow.armed ? qsTr("Used by the next start") : snapshotRow.running ? qsTr("Running now") : ""
                        Button {
                            objectName: "snapshotCancel"
                            visible: snapshotRow.armed
                            push: true
                            enabled: !root.busy
                            text: qsTr("Cancel…")
                            Accessible.name: qsTr("The next start uses the current system again")
                            onClicked: root.ask("cancel")
                        }
                        Button {
                            objectName: "snapshotStart"
                            visible: snapshotRow.modelData.startable && !snapshotRow.running && !snapshotRow.armed
                            push: true
                            enabled: !root.busy
                            text: qsTr("Start From It…")
                            Accessible.name: qsTr("Start from the snapshot: %1").arg(snapshotRow.title)
                            onClicked: {
                                const item = snapshotRow.modelData;
                                root.close();
                                root.startRequested(item);
                            }
                        }
                    }
                }
            }
        }
    }
}
