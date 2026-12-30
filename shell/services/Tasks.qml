pragma Singleton
pragma ComponentBehavior: Bound
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import "TasksLogic.js" as Logic

// The person's tasks (docs/specs/tasks.md; cahier des charges R-6.19.9): a line of text, a day if it has one, and whether it comes first. The
// Tasks widget and the day's briefing show them, Search adds them. They stay on this computer, in $stateDir/tasks.json (0600, written by this
// process: what a task says is on no command line).
Singleton {
    id: root

    property var items: []
    property bool loaded: false
    readonly property string path: Mode.stateDir + "/tasks.json"
    readonly property int maxItems: Logic.MAX_ITEMS
    readonly property int maxChars: Logic.TEXT_MAX

    readonly property string today: Logic.dayOf(clock.date)
    readonly property string tomorrow: Logic.plusDays(root.today, 1)
    onTodayChanged: Qt.callLater(root.sweep)

    readonly property var ordered: Logic.ordered(root.items, root.today)
    readonly property var pressing: Logic.pressing(root.items, root.today)
    readonly property var open: root.ordered.filter(t => t.done === 0)
    readonly property int doneToday: root.ordered.length - root.open.length
    readonly property bool full: root.open.length >= root.maxItems

    function read(text: string): var {
        return Logic.read(text, root.today);
    }
    function asked(text: string): var {
        return Logic.asked(text, root.today);
    }
    function find(id: int): var {
        return root.items.find(t => t.id === id) ?? null;
    }
    function late(task: var): bool {
        return Logic.isLate(task, root.today);
    }

    // "Today", "Tomorrow", a weekday of this week, else the date; "" for no day.
    function dayText(day: string): string {
        if (day === "")
            return "";
        const away = Logic.between(root.today, day);
        const date = Logic.dateOf(day);
        return away === 0 ? qsTr("Today") : away === 1 ? qsTr("Tomorrow") : away === -1 ? qsTr("Yesterday") : away > 1 && away < 7 ? Qt.locale().toString(date, "dddd")
            : Qt.locale().toString(date, date.getFullYear() === clock.date.getFullYear() ? "d MMMM" : "d MMMM yyyy");
    }
    // A late task's day: "Late, yesterday", "Late, 12 December".
    function lateText(task: var): string {
        return Logic.between(root.today, task.day) === -1 ? qsTr("Late, yesterday", "a task") : qsTr("Late, %1", "a task; its day").arg(root.dayText(task.day));
    }
    // What Search and the editor say of what was typed: "Today, first".
    function askedText(asked: var): string {
        return [root.dayText(asked.day), asked.first ? qsTr("first", "a task that comes before the others") : ""].filter(w => w !== "").join(", ");
    }
    // The tasks of one day, in their order.
    function on(day: string): var {
        return root.ordered.filter(t => t.day === day);
    }

    // Added before the file was read (Search is the first to ask for a task): they wait for it.
    property var early: []
    function add(asked: var): bool {
        if (asked === null || root.full)
            return false;
        if (!root.loaded) {
            root.early = root.early.concat([asked]);
            return true;
        }
        root.keep(Logic.added(root.items, asked, Date.now()));
        return true;
    }
    function toggle(id: int): void {
        const task = root.find(id);
        if (task !== null)
            root.keep(Logic.changed(root.items, id, {done: task.done === 0 ? Date.now() : 0}));
    }
    // `asked` as read(): what the editor holds.
    function change(id: int, asked: var): void {
        if (asked !== null)
            root.keep(Logic.changed(root.items, id, {text: asked.text, day: asked.day, first: asked.first}));
    }
    function remove(id: int): void {
        root.keep(Logic.removed(root.items, id));
    }
    function sweep(): void {
        if (root.loaded)
            root.keep(Logic.swept(root.items, root.today));
    }

    function keep(next: var): void {
        if (!root.loaded || next === root.items)
            return;
        root.items = next;
        file.write(Logic.serialize(next));
    }

    WallClock {
        id: clock
    }

    // The file is the person's alone before its first write: an atomic write keeps the mode of the file it replaces.
    Process {
        running: true
        command: ["sh", "-c", "umask 077; mkdir -p -m 700 \"$1\"; [ -e \"$2\" ] || install -m 600 /dev/null \"$2\"; chmod 600 \"$2\"", "sh", Mode.stateDir, root.path]
        onRunningChanged: {
            if (!running)
                file.path = root.path;
        }
    }

    function restored(text: string): void {
        if (root.loaded)
            return;
        const read = Logic.parse(text);
        if (!read.ok) {
            console.warn("tasks: " + root.path + " is not a file of tasks; kept as tasks.json.bak");
            Quickshell.execDetached(["cp", "-p", root.path, root.path + ".bak"]);
        }
        root.items = read.items;
        root.loaded = true;
        root.sweep();
        const early = root.early;
        root.early = [];
        for (const asked of early)
            root.add(asked);
    }

    StateFile {
        id: file
        onLoaded: root.restored(file.text())
        onLoadFailed: root.restored("")
    }
}
