pragma Singleton
pragma ComponentBehavior: Bound
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import "AgendaLogic.js" as Logic
import "TasksLogic.js" as Days

// The events of the person's calendars (docs/specs/agenda.md; ADR-0113; cahier des charges R-6.19.1), as the program grassfield-agenda keeps them:
// it reads the accounts of Settings › Agenda, the shell only asks it for a month at a time, and to read the accounts again every
// `agenda.refreshMs`. Without an account nothing runs: the accounts' file is watched, no program is started.
Singleton {
    id: root

    // Dev: the program built by apps/agenda/build-direct.sh (GRASSFIELD_AGENDA names another, for tests); the session: the package's, by its
    // whole path, never what PATH finds.
    readonly property string tool: Mode.dev ? (Mode.devValue("AGENDA") || Quickshell.shellPath("../.dev/build/grassfield-agenda")) : "/usr/lib/grassfield/grassfield-agenda"
    readonly property string accountsPath: Mode.stateDir + "/agenda/accounts.json"
    property bool present: false
    // {month: [events]}, for the months somebody asked for.
    property var months: ({})
    // {month: true}, for those of which the program left something out (too much, or too damaged; docs/specs/agenda.md AG14).
    property var gapMonths: ({})
    property bool refreshing: false

    readonly property real now: clock.date.getTime()
    readonly property string today: Days.dayOf(clock.date)
    readonly property string tomorrow: Days.plusDays(root.today, 1)
    readonly property var meeting: Logic.meeting(root.months, root.today, root.now)
    readonly property var next: Logic.next(root.months, root.today, root.tomorrow, root.now)

    function on(day: string): var {
        return Logic.on(root.months, day);
    }
    // Some events of that day may be missing: nobody says then that it is empty.
    function gapsOn(day: string): bool {
        return root.gapMonths[day.slice(0, 7)] === true;
    }
    // What is left of today.
    readonly property var rest: Logic.left(root.months, root.today, root.now)
    function joinable(event: var): bool {
        return Logic.joinable(event, root.now, Tokens.agendaJoinMs);
    }
    function join(event: var): void {
        if (event !== null && event.link !== "")
            Apps.openDetached(["xdg-open", event.link]);
    }

    // "09:00 – 10:30", "All day"; the end is left out where it has none.
    function hoursText(event: var): string {
        if (event.allDay)
            return qsTr("All day");
        const start = Appearance.timeText(new Date(event.start));
        return event.end > event.start ? qsTr("%1 – %2", "the hours of an event").arg(start).arg(Appearance.timeText(new Date(event.end))) : start;
    }
    function titleOf(event: var): string {
        return event.title !== "" ? event.title : qsTr("Untitled event");
    }

    // ---- reading ----

    property var waiting: []
    // A month that is about to be shown: read once, then again when the accounts are.
    function ask(month: string): void {
        if (root.months[month] === undefined)
            root.want(month);
    }
    function want(month: string): void {
        if (!root.present || !Logic.isMonth(month) || root.waiting.indexOf(month) >= 0 || reader.month === month)
            return;
        root.waiting = root.waiting.concat([month]);
        Qt.callLater(root.readNext);
    }
    // This month and tomorrow's, and those already shown.
    function readAgain(): void {
        if (!root.present) {
            root.months = {};
            root.gapMonths = {};
            root.waiting = [];
            return;
        }
        const wanted = [root.today.slice(0, 7), root.tomorrow.slice(0, 7)].concat(Object.keys(root.months));
        reader.again = reader.month !== "" && wanted.indexOf(reader.month) >= 0;
        for (const m of wanted)
            root.want(m);
    }
    function readNext(): void {
        if (reader.running || root.waiting.length === 0)
            return;
        reader.month = root.waiting[0];
        root.waiting = root.waiting.slice(1);
        reader.command = [root.tool, "events", "--from", reader.month + "-01", "--days", String(Logic.daysIn(reader.month))];
        reader.running = true;
    }

    Process {
        id: reader

        property string month: ""
        // The accounts were read while this month was: once more.
        property bool again: false

        stdout: StdioCollector {
            id: said
        }
        onRunningChanged: {
            if (reader.running || reader.month === "")
                return;
            const month = reader.month;
            const events = Logic.parse(said.text);
            const again = reader.again;
            reader.month = "";
            reader.again = false;
            if (events !== null && root.present) {
                const next = Object.assign({}, root.months);
                next[month] = events;
                const gaps = Object.assign({}, root.gapMonths);
                gaps[month] = Logic.gaps(said.text);
                root.gapMonths = gaps;
                root.months = next;
            }
            if (again)
                root.want(month);
            Qt.callLater(root.readNext);
        }
    }

    onTodayChanged: Qt.callLater(root.readAgain)
    onPresentChanged: root.readAgain()

    // A folder that is not there cannot be watched: it is made first, so that an account added later is seen.
    Process {
        running: true
        command: ["mkdir", "-p", "-m", "700", "--", Mode.stateDir + "/agenda"]
        onRunningChanged: {
            if (!running)
                accounts.path = root.accountsPath;
        }
    }

    FileView {
        id: accounts
        printErrors: false
        watchChanges: true
        onFileChanged: accounts.reload()
        onLoaded: {
            const had = root.present;
            root.present = Logic.hasAccounts(accounts.text());
            if (had && root.present)
                root.readAgain();
        }
        onLoadFailed: root.present = false
    }

    // ---- the accounts, again ----

    property real refreshed: 0
    onNowChanged: root.refreshDue()
    function refreshDue(): void {
        if (!root.present || refresher.running || root.now - root.refreshed < Tokens.agendaRefreshMs || (!Mode.dev && !Connectivity.fullyConnected))
            return;
        root.refreshed = root.now;
        refresher.running = true;
    }

    Process {
        id: refresher
        command: [root.tool, "refresh"]
        onRunningChanged: root.refreshing = refresher.running
    }

    WallClock {
        id: clock
        enabled: root.present
        onDateChanged: Qt.callLater(root.refreshDue)
    }
}
