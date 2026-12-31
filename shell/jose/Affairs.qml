import qs.notifications
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import "Affairs.js" as Logic

// What the person let José look through (ADR-0123 D-11, docs/specs/jose.md section 9): their memos, the messages of their phones, their notifications. Read once, when they ask for it,
// on this computer. Nothing is indexed, written or kept here: the items go to Jose.qml, which drops them with the panel.
Scope {
    id: root

    // The items that were read (Affairs.js), the newest first, and where they were looked for. `late`: a phone did not say everything in time.
    signal came(items: var, late: bool)

    readonly property bool messages: Settings.joseLooksInMessages && root.phones.length > 0
    readonly property bool on: Settings.joseLooksInMemos || root.messages || Settings.joseLooksInNotifications
    // The phones whose messages are allowed here: those of Connect by their identifier, those of Bluetooth by their address. A phone that does not give them says so.
    readonly property var phones: Array.from(new Set(Connect.devices.filter(d => Connect.can(d.id, "messages")).map(d => d.id).concat(Connect.callers.map(c => c.phone))))

    // What is looked through, in words: "Memos, Messages".
    readonly property string places: [Settings.joseLooksInMemos ? qsTr("Memos") : "", root.messages ? qsTr("Messages") : "", Settings.joseLooksInNotifications ? qsTr("Notifications") : ""].filter(t => t !== "").join(", ")

    // Not in the functions below: Quickshell gives a text there the file of the button that called them (docs/specs/i18n.md).
    readonly property var words: ({
            memo: qsTr("Memo"),
            messages: qsTr("Messages"),
            notification: qsTr("Notification"),
            withWhom: qsTr("With %1, %2", "over messages; %1: who with, %2: the day"),
            me: qsTr("Me", "who wrote a message: the person who reads this")
        })

    function day(time: double): string {
        return new Date(time).toLocaleDateString(Qt.locale(), Locale.LongFormat);
    }

    function clock(time: double): string {
        return Appearance.timeText(new Date(time), Qt.locale());
    }

    function look(): void {
        root.stop();
        if (!root.on)
            return;
        if (!Settings.joseLooksInMemos && !root.messages) {
            root.tell({memos: [], messages: [], late: false});
            return;
        }
        // Their words come on its standard output; its arguments name phones, never what is looked for.
        reader.command = Apps.helperScoped(["python3", "-I", Quickshell.shellPath("jose/affairs.py")].concat(Settings.joseLooksInMemos ? ["--memos"] : [], root.messages ? root.phones : []), "Grassfield Jose affairs");
        reader.wanted = true;
        reader.running = true;
    }

    function stop(): void {
        reader.wanted = false;
        reader.running = false;
    }

    function tell(said: var): void {
        const notices = Settings.joseLooksInNotifications ? Logic.notifications(Notifications.history, app => Notifications.previewShown(app), root.words, root.day, root.clock) : [];
        root.came(Logic.newest(Logic.memos(said.memos, root.words, root.day).concat(Logic.messages(said.messages, root.words, root.day, root.clock), notices)), said.late);
    }

    Process {
        id: reader

        property bool wanted: false

        stdout: StdioCollector {
            id: out
        }
        onRunningChanged: {
            if (running || !wanted)
                return;
            wanted = false;
            root.tell(Logic.parse(out.text) ?? {memos: [], messages: [], late: root.messages});
        }
    }

    Component.onDestruction: root.stop()
}
