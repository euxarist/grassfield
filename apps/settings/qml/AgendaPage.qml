pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Agenda.js" as Agenda

// Agenda (ADR-0113, docs/specs/agenda.md): the accounts whose events Grassfield reads, the calendars shown, how the last reading went,
// Refresh, Add an Account… and Remove…. Everything is asked of grassfield-agenda (SystemService.agenda); the pane keeps nothing. The
// program's file is watched: the shell refreshes it every half hour while there is an account. Main.qml opens the sheets.
SettingsPage {
    id: root

    required property var backend
    required property var system

    // Add an Account… (null), or the password or the address of an account that is refused.
    signal secretRequested(var account)
    signal removeRequested(var account)

    title: qsTr("Agenda")
    headingDetail: qsTr("The events of your calendars, read every half hour while there is an account here. Grassfield changes nothing in them.")

    // Agenda.parseAccounts: null until the program answered.
    property var accounts: null
    // Why the last thing asked did nothing.
    property string problem: ""
    // The Vault kept what it holds of an account that was removed.
    property bool secretLeft: false
    // The account of the calendar being shown again, "" when one is being hidden.
    property string shownAccount: ""
    // A calendar was shown again while the accounts were being read: they are read once more.
    property bool again: false
    readonly property bool installed: root.backend.agendaTool !== false
    readonly property bool reading: root.system.busy("agenda.refresh.act")
    readonly property bool hasAccounts: root.accounts !== null && root.accounts.length > 0
    readonly property string stateFile: root.backend.grassfieldStateDir + "/agenda/accounts.json"

    function readAccounts(): void {
        if (root.installed)
            root.system.agenda("accounts", [], null, "agenda.accounts");
    }

    function refresh(account: string): void {
        if (root.reading)
            root.again = true;
        else
            root.system.agenda("refresh", account === "" ? ["--asked"] : ["--asked", account], null, "agenda.refresh.act");
    }

    function show(account: string, calendar: string, on: bool): void {
        root.problem = "";
        root.accounts = Agenda.withShown(root.accounts, account, calendar, on);
        if (root.system.agenda("show", [account, calendar, on ? "on" : "off"], null, "agenda.show.act"))
            root.shownAccount = on ? account : "";
        else
            root.readAccounts(); // not done: the check goes back
    }

    Component.onCompleted: {
        if (!root.installed)
            return;
        root.backend.watch(root.stateFile);
        root.readAccounts();
    }

    AgendaWords {
        id: words
    }

    Connections {
        target: root.backend

        function onFinished(tag: string, ok: bool, output: string): void {
            if (!tag.startsWith("agenda."))
                return;
            const answer = Agenda.parseAnswer(output);
            // What was asked for its own sake says why it did not work; the sheet that adds says it itself.
            if (tag !== "agenda.add.act")
                root.problem = Agenda.whyNot(answer);
            if (tag === "agenda.remove.act")
                root.secretLeft = answer?.left === true;
            root.accounts = Agenda.parseAccounts(answer) ?? root.accounts;
            if (tag === "agenda.add.act") {
                root.readAccounts();
            } else if (tag === "agenda.refresh.act" && root.again) {
                root.again = false;
                root.refresh("");
            } else if (tag === "agenda.show.act" && ok && root.shownAccount !== "") {
                root.refresh(root.shownAccount); // what was not shown was not kept either
            }
        }

        function onFileChanged(path: string): void {
            if (path === root.stateFile)
                root.readAccounts();
        }
    }

    ActiveAgain {
        onReturned: root.readAccounts()
    }

    StateMessage {
        objectName: "agendaUnavailable"
        visible: !root.installed || root.accounts === null && root.problem !== ""
        width: parent.width
        glyph: "exclamationmark-triangle"
        text: qsTr("Your calendars cannot be read")
        detail: words.reason(root.installed ? root.problem : "program", "")
    }

    StateMessage {
        objectName: "agendaEmpty"
        visible: root.accounts !== null && root.accounts.length === 0
        width: parent.width
        glyph: "calendar"
        text: qsTr("No calendar yet")
        detail: qsTr("Add an account, the address of a calendar or a file to see your events in Grassfield. Until then, nothing is read.")
        actionText: qsTr("Add an Account…")
        onActionTriggered: root.secretRequested(null)
    }

    Repeater {
        // By their number: a check that changes leaves the rows, and the keyboard, where they are.
        model: root.accounts?.length ?? 0

        SettingsGroup {
            id: group
            required property int index
            readonly property var account: root.accounts?.[group.index] ?? null

            objectName: "agendaAccount"
            visible: group.account !== null
            caption: group.account?.name ?? ""

            SettingsRow {
                objectName: "agendaStatus"
                title: group.account !== null ? words.owner(group.account) : ""
                subtitle: group.account !== null ? words.status(group.account) : ""

                Row {
                    spacing: Tokens.spacingSm
                    Button {
                        objectName: "agendaAgain"
                        visible: group.account?.state === "refused" && group.account.kind !== "file"
                        push: true
                        text: group.account?.kind === "address" ? qsTr("Enter the Address…") : qsTr("Enter the Password…")
                        Accessible.name: qsTr("%1, %2", "a button, the account it is for").arg(text).arg(group.account?.name ?? "")
                        onClicked: root.secretRequested(group.account)
                    }
                    Button {
                        objectName: "agendaRemove"
                        push: true
                        text: qsTr("Remove…")
                        Accessible.name: qsTr("%1, %2", "a button, the account it is for").arg(text).arg(group.account?.name ?? "")
                        onClicked: root.removeRequested(group.account)
                    }
                }
            }

            Repeater {
                model: group.account?.calendars.length ?? 0

                SettingsRow {
                    id: calendarRow
                    required property int index
                    readonly property var calendar: group.account?.calendars[calendarRow.index] ?? null

                    objectName: "agendaCalendar"
                    title: calendarRow.calendar?.name ?? ""
                    check: true
                    checkedState: calendarRow.calendar?.shown ?? false
                    onCheckToggled: on => root.show(group.account.id, calendarRow.calendar.id, on)
                }
            }
        }
    }

    StateMessage {
        objectName: "agendaProblem"
        visible: root.hasAccounts && (root.problem !== "" || root.secretLeft)
        x: Tokens.spacingMd
        width: parent ? parent.width - 2 * Tokens.spacingMd : implicitWidth
        leading: true
        alert: true
        text: root.problem !== "" ? words.reason(root.problem, "") : qsTr("The Vault still holds the password or the address of the account that was removed: it could not be opened.")
    }

    SettingsGroup {
        visible: root.hasAccounts
        footnote: qsTr("Only the calendars that are checked are read and kept on this computer.")

        SettingsRow {
            Row {
                spacing: Tokens.spacingSm
                Button {
                    objectName: "agendaRefresh"
                    push: true
                    enabled: !root.reading
                    text: root.reading ? qsTr("Refreshing…") : qsTr("Refresh")
                    onClicked: {
                        root.problem = "";
                        root.refresh("");
                    }
                }
                Button {
                    objectName: "agendaAdd"
                    push: true
                    text: qsTr("Add an Account…")
                    onClicked: root.secretRequested(null)
                }
            }
        }
    }

    DevNote {
        system: root.system
    }
}
