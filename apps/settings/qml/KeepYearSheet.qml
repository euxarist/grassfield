import QtQuick
import Grassfield.Ui
import "Backups.js" as Backups

// Backups > Keep: from "Everything" to "One year", years of backups go at the next one. How many is asked of the program (`older`), which
// removes nothing; then the person says it.
Sheet {
    id: root

    required property var system
    readonly property string tag: "backup.older"
    // Backups.parseOlder, null while it is counted.
    property var older: null

    title: qsTr("Keep the backups for one year only?")
    message: {
        if (root.older === null)
            return qsTr("Counting the backups that would go…");
        const stays = qsTr("What stays: every backup of the last day, one a day for a week, one a week for five weeks and one a month for a year.");
        if (!root.older.known)
            return qsTr("The older backups go at the next one, for good. They could not be counted.") + " " + stays;
        return [root.older.count > 0 ? qsTr("Backups that go at the next one, for good: %1.").arg(Number(root.older.count).toLocaleString(Qt.locale(), "f", 0)) : qsTr("No backup is old enough to go now."),
            root.older.unknown.length > 0 ? qsTr("Places not counted, because they cannot be read now: %1.").arg(root.older.unknown.join(", ")) : "", stays].filter(s => s !== "").join(" ");
    }
    confirmText: qsTr("Keep One Year")
    destructive: true
    confirmEnabled: root.older !== null

    function openSheet(): void {
        root.older = null;
        root.open();
        if (!root.system.backup("older", [], null, root.tag))
            root.older = Backups.parseOlder({ok: false});
    }

    Connections {
        target: root.system.backend
        enabled: root.shown

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag === root.tag)
                root.older = Backups.parseOlder(Backups.parseAnswer(ok, output));
        }
    }

    onAccepted: root.system.backup("set", [], {keep: "year"}, "backup.act")
}
