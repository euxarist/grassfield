pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import qs.services
import qs.widgets

// The harness of tests/shell/day_shown.sh: its part is in $PART.
ShellRoot {
    id: root

    readonly property string part: Quickshell.env("PART")
    property int step: 0
    property var asked: null

    function check(name: string, ok: bool): void {
        console.info((ok ? "PASS: " : "FAIL: ") + name);
    }
    function same(name: string, was: var, wanted: var): void {
        root.check(name + (JSON.stringify(was) === JSON.stringify(wanted) ? "" : " (" + JSON.stringify(was) + ", not " + JSON.stringify(wanted) + ")"), JSON.stringify(was) === JSON.stringify(wanted));
    }
    function named(item: var, name: string): var {
        if (item === null || item === undefined)
            return null;
        if (item.objectName === name)
            return item;
        for (const c of item.children ?? []) {
            const found = root.named(c, name);
            if (found !== null)
                return found;
        }
        return null;
    }
    function rows(item: var): var {
        const out = item.task !== undefined && item.words !== undefined ? [item] : [];
        for (const c of item.children ?? [])
            out.push(...root.rows(c));
        return out;
    }
    function host(id: string, size: string): var {
        const tile = tileComponent.createObject(stage, {entry: {uid: "t", id: id, size: size}});
        tile.editorRequested.connect((kind, subject) => root.asked = {kind: kind, subject: subject});
        return tile;
    }

    FloatingWindow {
        implicitWidth: 800
        implicitHeight: 800

        Item {
            id: stage
            anchors.fill: parent
        }
    }
    Component {
        id: tileComponent
        WidgetHost {}
    }
    Component {
        id: editorComponent
        WidgetEditor {}
    }

    Timer {
        interval: 700
        running: true
        repeat: true
        onTriggered: {
            root.step++;
            if (root.part === "tasks" && Tasks.loaded)
                root.tasks();
            else if (root.part === "again" && Tasks.loaded)
                root.again();
            else if (root.part === "agenda")
                root.agenda();
            if (root.step > 40) {
                root.check("the part ended in time", false);
                Qt.quit();
            }
        }
    }
    function end(): void {
        console.info("part done");
        Qt.quit();
    }

    // ---- the tasks ----
    property int turn: 0
    function tasks(): void {
        switch (root.turn++) {
        case 0: {
            root.same("the list is empty", Tasks.ordered, []);
            const e = editorComponent.createObject(stage, {edit: {kind: "task", subject: {task: 0, day: ""}}});
            const field = root.named(e, "taskField");
            field.text = "Call Ewa tomorrow";
            root.same("a typed day is the one chosen", root.named(e, "taskDays").value, Tasks.tomorrow);
            root.named(e, "taskSave").clicked();
            root.same("the task is there, without its day in its words", Tasks.ordered.map(t => [t.text, t.day]), [["Call Ewa", Tasks.tomorrow]]);
            // The day chosen under the words comes before the day typed.
            const f = editorComponent.createObject(stage, {edit: {kind: "task", subject: {task: 0, day: ""}}});
            root.named(f, "taskField").text = "Pay the rent tomorrow";
            root.named(f, "taskDays").picked(Tasks.today);
            root.named(f, "taskFirst").checked = true;
            root.named(f, "taskSave").clicked();
            root.same("the choice wins", Tasks.ordered.map(t => [t.text, t.day, t.first]), [["Pay the rent", Tasks.today, true], ["Call Ewa", Tasks.tomorrow, false]]);
            e.destroy();
            f.destroy();
            return;
        }
        case 1: {
            const list = editorComponent.createObject(stage, {edit: {kind: "tasks", subject: ""}});
            const add = root.named(list, "taskAdd");
            for (let i = 1; i <= 12; i++) {
                add.text = "Thing " + i;
                add.accepted();
            }
            root.same("Return after Return, each is added and the field is empty again", [Tasks.open.length, add.text], [14, ""]);
            add.text = "   ";
            add.accepted();
            root.same("nothing is not a task", Tasks.open.length, 14);
            list.destroy();
            return;
        }
        case 2:
            for (const size of ["small", "medium", "large"]) {
                const tile = root.host("tasks", size);
                root.check("the Tasks widget is made, " + size, tile.widget !== null);
                const rows = root.rows(tile);
                root.asked = null;
                if (size === "small") {
                    root.same("small: how many", root.named(tile, "tasksCount").text, "14");
                    tile.widget.openRequested();
                    root.same("small: a click opens the list", root.asked.kind, "tasks");
                } else {
                    root.check(size + ": the rows and the line of the others fit (" + rows.length + ")", rows.length > 1 && rows.length < 14 && rows[0].words === "Pay the rent" && rows.every(r => r.mapToItem(tile, 0, r.height).y <= tile.height));
                    rows[0].opened();
                    root.same(size + ": a task opens", root.asked, {kind: "task", subject: {task: rows[0].task, day: ""}});
                    root.named(tile, "tasksAdd").clicked();
                    root.same(size + ": + asks for a new one", root.asked, {kind: "task", subject: {task: 0, day: ""}});
                }
                tile.destroy();
            }
            return;
        case 3: {
            const rent = Tasks.ordered[0];
            Tasks.toggle(rent.id);
            root.same("done, it is the last one", [Tasks.ordered[Tasks.ordered.length - 1].text, Tasks.doneToday, Tasks.open.length], ["Pay the rent", 1, 13]);
            const call = Tasks.ordered.find(t => t.text === "Call Ewa");
            const e = editorComponent.createObject(stage, {edit: {kind: "task", subject: {task: call.id, day: ""}}});
            root.same("the editor has its words and its day", [root.named(e, "taskField").text, root.named(e, "taskDays").value], ["Call Ewa", Tasks.tomorrow]);
            e.destroy();
            const tile = root.host("calendar", "large");
            root.check("the Calendar widget is made, large", tile.widget !== null);
            tile.destroy();
            return;
        }
        case 5:
            root.end();
        }
    }

    function again(): void {
        root.same("a new session finds the tasks, done ones too", [Tasks.open.length, Tasks.doneToday], [13, 1]);
        root.end();
    }

    // ---- the agenda ----
    Process {
        id: accounts
        property int round: 0
        command: ["sh", "-c", "printf '{\"accounts\":[{\"id\":\"x\",\"read\":%s}]}' \"$2\" > \"$1.new\" && mv \"$1.new\" \"$1\"", "sh", Quickshell.env("ACCOUNTS"), String(accounts.round)]
    }
    Process {
        id: retitle
        command: ["sh", "-c", "echo Moved > \"$1\"", "sh", Quickshell.env("TITLE")]
    }
    function agenda(): void {
        switch (root.turn) {
        case 0:
            root.same("no account: nothing", [Agenda.present, Agenda.rest, Agenda.meeting], [false, [], null]);
            accounts.running = true;
            root.turn++;
            return;
        case 1:
            if (Agenda.rest.length === 0)
                return;
            root.same("today's events, without the refused one and the one that is over", Agenda.rest.map(e => e.id), ["c", "a"]);
            root.same("the day has the one that is over too", Agenda.on(Agenda.today).map(e => e.id), ["c", "b", "a"]);
            root.same("a meeting goes on, and one can join it", [Agenda.meeting.id, Agenda.joinable(Agenda.meeting)], ["a", true]);
            for (const size of ["small", "medium", "large"]) {
                const tile = root.host("calendar", size);
                root.check("the Calendar widget says today's events, " + size, tile.widget.Accessible.name.indexOf(size === "large" ? "Stand-up" : "Holiday") > 0);
                if (size === "large")
                    root.check("large: today's list is under the month", root.named(tile, "todayList").visible && root.named(tile, "eventJoin") !== null);
                root.asked = null;
                tile.widget.openRequested();
                root.same("Return opens today, " + size, root.asked, {kind: "day", subject: Agenda.today});
                tile.destroy();
            }
            {
                const day = editorComponent.createObject(stage, {edit: {kind: "day", subject: Agenda.today}});
                const add = root.named(day, "taskAdd");
                add.text = "Bring the badge";
                add.accepted();
                day.destroy();
            }
            retitle.running = true;
            root.turn++;
            return;
        case 2:
            accounts.round = 1;
            accounts.running = true;
            root.turn++;
            return;
        case 3:
            if (Agenda.on(Agenda.today).find(e => e.id === "a").title !== "Moved")
                return;
            root.check("the accounts were read again: what is shown follows", true);
            root.same("a task added on a day has that day, before the tasks' file was read too", Tasks.on(Agenda.today).filter(t => t.done === 0).map(t => t.text), ["Bring the badge"]);
            root.turn++;
            return;
        case 5:
            root.end();
            return;
        default:
            root.turn++;
        }
    }
}
