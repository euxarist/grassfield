pragma ComponentBehavior: Bound
import QtQuick
import Quickshell

// The Apps grid on its FIRST opening is where every later one puts it: as AppsWindow does, the items arrive while the window is hidden,
// the opening calls toBeginning() and the cell pool is filled after the first frame; the first row must sit below the chips
// (contentY = -topMargin), not under them, and must stay there once the first frames are drawn (no jump), with the same cells: a press
// on one is not lost to the pool. A cell holds what it shows and no more (GF-RQ-203: a page of cells is one step of the click that opens
// Apps, and the parts of a folder, of a list and of the delete mode were more than half of it). Run by
// scripts/dev/test.sh: `qs -p tests/shell/apps_grid_first` (offscreen); prints "apps-grid-first: PASS" or FAIL.
// AppsGrid.qml and AppsCell.qml are symlinks to shell/apps, next to links to the shell modules (as apps_panel_perf).
ShellRoot {
    id: root

    property var seen: []
    property int frames: 0
    property bool judged: false
    property var firstCells: []
    property bool poolSeen: false

    // The parts of a cell by their object names, and how many texts it holds.
    function partsOf(cell: var): var {
        const names = [];
        let texts = 0;
        const walk = [cell];
        while (walk.length > 0) {
            const item = walk.pop();
            if (["appsRemovePlate", "appsRemove", "appsFolder"].indexOf(item.objectName) >= 0)
                names.push(item.objectName);
            // An ElidedText: one that is cut has a tooltip of its own.
            if (item.tipText !== undefined)
                ++texts;
            for (const child of item.children)
                walk.push(child);
        }
        return names.sort().join("+") + ":" + texts;
    }

    function cells(): var {
        const out = [];
        // qmllint disable missing-property
        for (let i = 0; i < 14; i++)
            out.push(grid.itemAtIndex(i));
        // qmllint enable missing-property
        return out;
    }

    // What the cells hold in each form of the grid, "" when it is what they show.
    function wrongParts(): string {
        const wrong = [];
        const check = (what, index, want) => {
            // qmllint disable missing-property
            grid.toBeginning();
            const got = root.partsOf(grid.itemAtIndex(index));
            // qmllint enable missing-property
            if (got !== want)
                wrong.push(what + " holds " + got + ", wanted " + want);
        };
        const list = root.items();
        list[1] = {key: "folder:1", id: "folder:1", name: "Games", detail: "2 apps", rec: null, folder: true, apps: [list[3], list[4]]};
        // qmllint disable missing-property
        grid.keepScroll = false;
        grid.items = list;
        check("an app", 0, ":1");
        check("a folder", 1, "appsFolder:1");
        grid.removable = item => item.id === list[2].id;
        grid.editing = true;
        // Its button's word is the second text.
        check("an app the Store may remove", 2, "appsRemove+appsRemovePlate:2");
        check("another app of the delete mode", 0, ":1");
        grid.editing = false;
        check("the app after the delete mode", 2, ":1");
        grid.list = true;
        check("an app in a list", 0, ":3");
        grid.list = false;
        check("the app after the list", 0, ":1");
        // qmllint enable missing-property
        return wrong.join("; ");
    }

    function items(): var {
        const out = [];
        for (let i = 0; i < 120; i++) {
            const rec = {id: "fake" + i + ".desktop", name: "App " + i, genericName: "", comment: "", keywords: [], icon: "application-x-executable"};
            out.push({key: "app:" + rec.id, id: rec.id, name: rec.name, rec: rec});
        }
        return out;
    }

    function finish(): void {
        const want = -grid.topMargin;
        const now = root.cells();
        const moved = root.firstCells.length === 0 || root.firstCells.some((c, i) => c === null || c !== now[i]);
        // The installed apps changed (keepScroll): a grid at its top stays there, one scrolled keeps its place.
        // qmllint disable missing-property
        grid.keepScroll = true;
        grid.items = root.items().reverse();
        const refreshed = grid.contentY;
        grid.contentY = 300;
        grid.items = root.items();
        const kept = grid.contentY;
        // qmllint enable missing-property
        if (refreshed !== want || kept !== 300)
            root.seen.push(refreshed, kept);
        const bad = root.seen.filter(y => Math.abs(y - want) > 0.5);
        console.info("apps-grid-first: contentY after the opening and at each frame:", root.seen.join(", "), "(wanted", want + ")");
        const fails = [];
        if (bad.length > 0 || root.seen.length === 0)
            fails.push("the first opening is not in place");
        if (!root.poolSeen)
            fails.push("the cell pool was not filled");
        if (moved)
            fails.push("the cells on screen are not those of the first frame");
        const wrong = root.wrongParts();
        if (wrong !== "")
            fails.push(wrong);
        console.info(fails.length === 0 ? "apps-grid-first: PASS" : "apps-grid-first: FAIL " + fails.join("; "));
        Qt.quit();
    }

    FloatingWindow {
        id: win
        implicitWidth: 844
        implicitHeight: 560
        visible: false
        color: "black"

        // The symlinked component is resolved by Quickshell from this directory; qmllint cannot see it.
        // qmllint disable import unresolved-type missing-property unqualified
        AppsGrid {
            id: grid
            // As AppsWindow: below the chips, a margin above the first row, a bottom margin.
            y: 46
            width: parent.width
            height: parent.height - y
            topMargin: 38
            bottomMargin: 12
            cellWidth: width / 7
            cellHeight: 102
            items: []
            selectedIndex: -1
            ringVisible: false
            onPoolRowsChanged: root.poolSeen = root.poolSeen || poolRows > 0
        }
        // qmllint enable import unresolved-type missing-property unqualified

        Connections {
            target: win.visible ? grid.Window.window : null

            function onFrameSwapped(): void {
                root.seen.push(grid.contentY);
                root.frames++;
                // The first frame is drawn: judge it, and what a moment of later frames does to it (no jump).
                if (!settle.running && !root.judged) {
                    root.firstCells = root.cells();
                    // qmllint disable missing-property
                    grid.warmPool();
                    // qmllint enable missing-property
                    settle.start();
                }
            }
        }
    }

    Component.onCompleted: {
        Qt.callLater(() => {
            // The list is built before the window is shown (AppsController).
            // qmllint disable missing-property
            grid.items = root.items();
            // qmllint enable missing-property
            Qt.callLater(() => {
                // The opening (AppsWindow.onShownChanged).
                win.visible = true;
                grid.toBeginning();
                root.seen.push(grid.contentY);
            });
        });
    }

    // A short wait after the first frame for the view to settle; the long timer below is only a safety net.
    Timer {
        id: settle
        interval: 400
        onTriggered: {
            root.judged = true;
            root.finish();
        }
    }

    Timer {
        interval: 15000
        running: true
        onTriggered: root.finish()
    }
}
