pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.menubar
import Grassfield.Ui

// Body of tests/integration/tray_host.sh (named host.qml so the plain tests/shell/*/shell.qml loop skips it; run it through that
// script, which gives it a PRIVATE session bus). The real StatusNotifier host (TrayHost, Quickshell SystemTray) against test
// items (tests/fixtures/status-item.py): two items with the SAME id get two slots, a Passive one gets none, a status change
// shows it, the SNI calls and the DBusMenu rows and events arrive intact, and an item whose process dies leaves no slot.
// Then a menu of 450 rows with submenus (the stability audit of 2026-12-30, ST-V01): its rows are made once, 200 of them and a row
// that says how many are not shown, and a submenu is read from the application only when the menu opens it.
ShellRoot {
    id: root

    readonly property string dir: Quickshell.env("GF_TEST_DIR")
    readonly property string fixture: Quickshell.env("GF_FIXTURE")
    property var failures: []
    property int stepIndex: 0
    property int waited: 0
    property var sniA: null
    property var sniB: null
    property var sniD: null
    property real longStart: 0

    function check(name: string, ok: bool): void {
        if (ok)
            console.info("tray-test: ok " + name);
        else {
            console.warn("tray-test: FAIL " + name);
            failures.push(name);
        }
    }

    function byTitle(title: string): var {
        const all = TrayHost.items;
        for (let i = 0; i < all.length; i++) {
            if (all[i].title === title)
                return all[i];
        }
        return null;
    }

    component Fixture: Process {
        id: proc

        required property string name
        property var extra: []
        environment: ({GF_TEST_BUS: "1"})
        command: ["python3", "-I", root.fixture, "--log", root.dir + "/" + name + ".log", "--ready", root.dir + "/" + name + ".ready", "--set-status-file", root.dir + "/" + name + ".status"].concat(extra)
        stderr: StdioCollector {
            onStreamFinished: if (text !== "")
                console.warn("tray-test: fixture " + proc.name + ": " + text)
        }
    }

    Fixture {
        id: procA
        name: "a"
        extra: ["--id", "chrome_status_icon_1", "--title", "Item A"]
    }

    Fixture {
        id: procB
        name: "b"
        extra: ["--id", "chrome_status_icon_1", "--title", "Item B", "--only-menu"]
    }

    Fixture {
        id: procC
        name: "c"
        extra: ["--id", "passive-one", "--title", "Item C", "--status", "Passive"]
    }

    FileView {
        id: logA
        path: root.dir + "/a.log"
        watchChanges: true
        printErrors: false
    }

    FileView {
        id: logB
        path: root.dir + "/b.log"
        watchChanges: true
        printErrors: false
    }

    Fixture {
        id: procD
        name: "d"
        extra: ["--id", "long-menu", "--title", "Item D", "--only-menu", "--entries", "450"]
    }

    FileView {
        id: logD
        path: root.dir + "/d.log"
        watchChanges: true
        printErrors: false
    }

    // The ids of the fixture's log lines "<word> <id>" ("getlayout 0"), or "event <id> <word>" ("event 4 opened": what Quickshell
    // tells the application when a submenu's QsMenuOpener takes it; the menu itself gets AboutToShow and one GetLayout of everything).
    function logged(view: var, word: string): var {
        const lines = readLog(view).split("\n").map(l => l.split(" "));
        return lines.filter(l => l[0] === word).map(l => Number(l[1])).concat(lines.filter(l => l[0] === "event" && l[2] === word).map(l => Number(l[1])));
    }

    function readLog(view: var): string {
        view.reload();
        return view.text();
    }

    TrayMenuNode {
        id: probe
    }

    // The long menu, as the status item's menu shows it (shell/overlay/TrayMenu.qml): a PopupMenu and its node.
    TrayMenuNode {
        id: long
        menu: shown
    }

    PopupMenu {
        id: shown
        model: long.rows
    }

    // Each step returns true when done; a step that does not finish within 100 ticks (10 s) fails the run.
    readonly property var steps: [
        () => {
            console.info("tray-test: host enabled=" + TrayHost.enabled);
            check("host enabled on the private bus", TrayHost.enabled);
            procA.running = true;
            procB.running = true;
            procC.running = true;
            return true;
        },
        () => {
            if (TrayHost.items.length < 2)
                return false;
            root.sniA = byTitle("Item A");
            root.sniB = byTitle("Item B");
            check("two items with the same id get two distinct slots", root.sniA !== null && root.sniB !== null && root.sniA !== root.sniB && root.sniA.id === root.sniB.id);
            check("a Passive item has no slot", byTitle("Item C") === null && TrayHost.items.length === 2);
            check("title and icon", root.sniA.title === "Item A" && root.sniA.icon !== "");
            check("A: has a menu, is not ItemIsMenu", root.sniA.hasMenu && !root.sniA.onlyMenu);
            check("B: has a menu, ItemIsMenu", root.sniB.hasMenu && root.sniB.onlyMenu);
            root.sniA.activate();
            root.sniA.secondaryActivate();
            root.sniA.scroll(120, false);
            root.sniA.scroll(-120, true);
            return true;
        },
        () => {
            const t = readLog(logA);
            if (t.indexOf("scroll -120 horizontal") < 0)
                return false;
            check("Activate, SecondaryActivate and Scroll reach the application", t.indexOf("activate ") >= 0 && t.indexOf("secondaryactivate ") >= 0 && t.indexOf("scroll 120 vertical") >= 0);
            probe.handle = root.sniB.menu;
            return true;
        },
        () => {
            if (probe.rows.length < 5)
                return false;
            const r = probe.rows;
            check("menu rows: label, separator, checked toggle, submenu, disabled",
                r[0].text === "Open" && r[1].separator === true && r[2].text === "Mute" && r[2].checked === true
                && r[3].text === "More" && r[3].submenu !== undefined && r[4].text === "Disabled" && r[4].enabled === false);
            return true;
        },
        () => {
            const sub = probe.rows[3].submenu;
            check("a submenu is not read before it is opened: its row carries one empty row, and the application was not asked",
                sub.length === 1 && sub[0].text === "" && sub[0].enabled === false && probe.openRows.length === 0 && logged(logB, "opened").indexOf(4) < 0);
            // A host with no PopupMenu says which row is open.
            probe.openRow = 3;
            return true;
        },
        () => {
            const sub = probe.openRows;
            if (sub.length < 1)
                return false;
            // The application's own log is written a moment after the rows are here.
            if (logged(logB, "opened").indexOf(4) < 0)
                return false;
            check("submenu rows, and the application is told that its submenu opened", sub[0].text === "Sub A");
            probe.openRow = -1;
            check("a closed submenu has no node", probe.openRows.length === 0 && probe.slot === null);
            probe.rows[0].entry.triggered();
            return true;
        },
        () => {
            const t = readLog(logB);
            if (t.indexOf("event 1 clicked") < 0)
                return false;
            check("choosing a row sends the DBusMenu click to the application", true);
            // Status change: the Passive item becomes Active and gets a slot.
            Quickshell.execDetached(["sh", "-c", "printf Active > '" + root.dir + "/c.status'"]);
            return true;
        },
        () => {
            if (TrayHost.items.length < 3)
                return false;
            check("a Passive item that turns Active gets a slot", byTitle("Item C") !== null);
            Quickshell.execDetached(["sh", "-c", "printf Passive > '" + root.dir + "/a.status'"]);
            return true;
        },
        () => {
            if (byTitle("Item A") !== null)
                return false;
            check("an item that turns Passive loses its slot", TrayHost.items.length === 2);
            procB.signal(9);
            return true;
        },
        () => {
            if (byTitle("Item B") !== null)
                return false;
            check("a dead item leaves no phantom slot", !TrayHost.alive(root.sniB) && TrayHost.items.length === 1);
            procD.running = true;
            return true;
        },
        () => {
            root.sniD = byTitle("Item D");
            if (root.sniD === null)
                return false;
            root.longStart = Date.now();
            long.handle = root.sniD.menu;
            return true;
        },
        () => {
            if (long.rows.length < 5)
                return false;
            const r = long.rows;
            const ms = Date.now() - root.longStart;
            console.info("tray-test: 450 rows read in " + ms + " ms, rows made " + long.builds + " time(s)");
            check("a long menu shows 200 rows and says how many it does not show",
                r.length === 201 && r[0].text === "Entry 1" && r[199].text === "Entry 200" && r[200].enabled === false && r[200].text === "250 more items are not shown"
                && r[200].entry === undefined && r[200].submenu === undefined);
            check("its rows are made once per turn, not once per entry", long.builds <= 3);
            check("read within two seconds", ms < 2000);
            check("no submenu is read before it is opened", r[2].submenu.length === 1 && r[2].submenu[0].text === "" && logged(logD, "opened").every(id => id === 0)
                && logged(logD, "getlayout").every(id => id === 0) && logged(logD, "getlayout").length <= 3);
            // Right on the third row: its submenu opens with the keyboard.
            shown.openSubmenuAt(2, false, true);
            return true;
        },
        () => {
            const sub = shown.submenuItem;
            if (sub === null || sub.model.length < 2 || logged(logD, "opened").indexOf(1003) < 0)
                return false;
            check("an opened submenu gets its rows from the application", sub.model[0].text === "Entry 3, first" && sub.model[1].text === "Entry 3, second" && long.openRows.length === 2);
            check("opened with the keyboard, its first row has the highlight", sub.currentIndex === 0);
            check("only that submenu was announced to the application", logged(logD, "opened").filter(id => id !== 0).every(id => id === 1003));
            check("a submenu's own submenu waits too", sub.model[0].submenu.length === 1 && sub.model[0].submenu[0].text === "");
            sub.openSubmenuAt(0, false, false);
            return true;
        },
        () => {
            const deep = shown.submenuItem && shown.submenuItem.submenuItem;
            if (!deep || deep.model.length < 1 || deep.model[0].text === "")
                return false;
            check("a submenu of a submenu is read when it is opened", deep.model[0].text === "Entry 3, deep" && deep.currentIndex === -1);
            // The pointer goes to another row: its submenu, with its own rows, never the previous one's.
            shown.openSubmenuAt(6, false, false);
            const next = shown.submenuItem;
            check("another row's submenu opens with the row that waits", next !== null && next.model.length === 1 && next.model[0].text === "");
            return true;
        },
        () => {
            const sub = shown.submenuItem;
            if (sub === null || sub.model.length < 2)
                return false;
            check("then with its own rows", sub.model[0].text === "Entry 7, first" && sub.currentIndex === -1);
            shown.openIndex = -1;
            check("closed: nothing is read any more", long.slot === null && long.openRows.length === 0);
            check("the long menu's rows were not made again for its submenus", long.builds <= 3);
            procD.signal(9);
            return true;
        },
        () => {
            if (byTitle("Item D") !== null)
                return false;
            check("the long menu's item is gone with its application", long.rows.length === 0 || !TrayHost.alive(root.sniD));
            return true;
        }
    ]

    Timer {
        interval: 100
        running: true
        repeat: true
        onTriggered: {
            if (root.stepIndex >= root.steps.length) {
                running = false;
                console.info(root.failures.length === 0 ? "tray-test: PASS" : "tray-test: FAIL " + root.failures.join("; "));
                Qt.quit();
                return;
            }
            if (root.steps[root.stepIndex]()) {
                root.stepIndex++;
                root.waited = 0;
            } else if (++root.waited > 100) {
                root.check("step " + root.stepIndex + " finished in time", false);
                root.stepIndex = root.steps.length;
            }
        }
    }
}
