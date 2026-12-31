pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import qs.lib
import qs.notifications
import qs.platform
import qs.search
import qs.services

// The commands a person keeps (ADR-0094 D-13), on the REAL Search, store and services over the test's own files (tests/shell/search_keep.sh).
// Prints "search-keep: PASS" or the failures. KEEP_PART: "make" starts without a file, "read" with one written by hand, "keys" with
// shortcuts.lua beside it (ADR-0097).
ShellRoot {
    id: root

    property var failures: []
    property var until: null
    property string waited: ""
    property int ticks: 0

    function check(name: string, ok: bool): void {
        if (!ok)
            failures.push(name);
    }

    function when(name: string, cond: var, then: var): void {
        waited = name;
        until = {cond: cond, then: then};
        ticks = 0;
    }

    function after(ms: int, then: var): void {
        const from = Date.now();
        when(ms + " ms", () => Date.now() - from >= ms, then);
    }

    function finish(): void {
        console.log(failures.length === 0 ? "search-keep: PASS" : "search-keep: FAIL " + failures.join("; "));
        Qt.exit(failures.length === 0 ? 0 : 1);
    }

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            const u = root.until;
            if (u === null)
                return;
            // Counted first: a condition that throws ends the test too. Longer than a list waits for a window that never opens.
            if (++root.ticks * interval > Tokens.searchStepWindowWaitMs * 2) {
                root.check("waited in vain for " + root.waited, false);
                root.until = null;
                root.finish();
            } else if (u.cond()) {
                root.until = null;
                u.then();
            }
        }
    }

    // The compositor: no window at first.
    QtObject {
        id: fakeWindows

        property bool canTile: true
        property bool canArrange: true
        property var toplevels: ({values: []})
        property var calls: []

        function toplevelByAddress(address: string): var {
            return toplevels.values.find(t => t.address === address) ?? null;
        }
        function addressOf(top: var): string {
            return top.address;
        }
        function isMinimized(top: var): bool {
            return false;
        }
        function mostRecent(list: var): var {
            return list.length > 0 ? list[list.length - 1] : null;
        }
        function tile(top: var, place: string): bool {
            calls.push("tile " + top.address + " " + place);
            return true;
        }
    }

    // The plugin's reply about the windows' places, one event-loop turn later as the real one.
    QtObject {
        id: fakeTiling

        property var places: ({})
        signal placesRead

        function refresh(): void {
            Qt.callLater(() => placesRead());
        }
    }

    Search {
        id: search
    }

    property int resets: 0
    property int locks: 0

    Connections {
        target: SessionState

        function onLockRequested(reason: string): void {
            root.locks++;
        }
    }

    // Settings, which writes the shortcuts too.
    FileView {
        id: settingsFile
        path: SessionConfig.shortcutsPath
        blockLoading: true
        blockWrites: true
    }

    Connections {
        target: search

        function onQueryReset(): void {
            root.resets++;
        }
    }

    function row(title: string): var {
        return search.items.find(i => i.title === title);
    }

    function press(title: string): bool {
        const it = row(title);
        if (it === undefined)
            return false;
        search.activate(it, false);
        return true;
    }

    function act(title: string, action: string): void {
        search.selected = search.items.findIndex(i => i.title === title);
        root.check("the actions of " + title, search.openActions());
        search.runAction("x:" + action);
    }

    readonly property var file: search.commandStore.data.kept

    function make(): void {
        search.show("keep");
        check("nothing to keep before a list ran", row("Keep as a Command…") === undefined);
        search.hide();
        check("a list runs", Steps.run([{action: "appearance", value: "dark"}, {action: "open", value: "org.test.Paper"}, {action: "settings", value: "sound"}]));
        when("the list to end", () => Settings.dark && Steps.goOn === null, () => {
            // Typed again: the rows of the words that are there already do not change.
            search.show("");
            search.setQuery("keep");
            const offer = row("Keep as a Command…");
            check("the last list can be kept", offer !== undefined && offer.subtitle === "Dark Appearance, Open Paper, Open Settings: Sound");
            check("the row runs", press("Keep as a Command…"));
            check("Search stays open and asks for a name", search.open && search.naming && root.resets === 1);
            check("with what the list does as a name to start from", search.query === "Dark Appearance, Open Paper, Open Settings: Sound");
            check("one row: what Return does", search.items.length === 1 && search.items[0].kind === "keep" && search.items[0].title.startsWith("Keep “"));
            search.setQuery("   ");
            check("no name, no command", search.items[0].title === "Type a name for this command");
            search.activateSelected(false);
            check("nothing kept without a name", search.naming && root.file.length === 0);
            // Words that find something while Search searches find nothing while a name is typed.
            search.setQuery("Work mode");
            check("still one row", search.items.length === 1 && search.items[0].title === "Keep “Work mode”");
            search.activateSelected(false);
            check("kept", !search.naming && root.file.length === 1 && root.file[0].name === "Work mode" && /^kept\.[0-9a-f]{32}$/.test(root.file[0].id));
            check("its list, checked", JSON.stringify(root.file[0].steps) === JSON.stringify([{action: "appearance", value: "dark"}, {action: "open", value: "org.test.Paper"}, {action: "settings", value: "sound"}]));
            check("Search shows it", search.query === "Work mode" && search.items[0].title === "Work mode" && search.items[0].subtitle === "Dark Appearance, Open Paper, Open Settings: Sound");
            Settings.setAppearance("light");
            when("the light appearance", () => !Settings.dark, () => runKept());
        });
    }

    function runKept(): void {
        check("the command runs", press("Work mode"));
        check("Search closed", !search.open);
        when("the list again", () => Settings.dark && Steps.goOn === null, () => {
            // A window in front, and one of an app, go into the file without an address.
            fakeWindows.toplevels = {values: [{appId: "org.test.Paper", address: "a1"}]};
            check("a list of windows runs", Steps.run([{action: "place", value: "left", app: "org.test.Paper"}, {action: "place", value: "right", window: "a1"}]));
            when("the windows", () => Steps.goOn === null && fakeWindows.calls.length === 2, () => rename());
        });
    }

    function rename(): void {
        search.show("keep");
        press("Keep as a Command…");
        search.setQuery("work MODE");
        check("the same name replaces that command", search.items[0].title === "Replace “work MODE”");
        search.setQuery("Side by side");
        search.activateSelected(false);
        check("no address in the file", root.file.length === 2 && JSON.stringify(root.file[1].steps) === JSON.stringify([{action: "place", value: "left", app: "org.test.Paper"}, {action: "place", value: "right", front: true}]));
        // No window is in front of this Search: the command says so and runs nothing.
        const calls = fakeWindows.calls.length;
        press("Side by side");
        check("what is missing is said", search.open && search.clipNotice.startsWith("Can’t run: no such window is open") && fakeWindows.calls.length === calls);
        act("Side by side", "rename");
        check("rename asks", search.naming && search.query === "Side by side" && search.items[0].title === "Rename to “Side by side”");
        search.setQuery("Work Mode");
        check("a name that is taken", search.items[0].title === "“Work Mode” is already a command");
        search.activateSelected(false);
        check("changes nothing", search.naming && root.file[1].name === "Side by side");
        search.setQuery("Two halves");
        search.activateSelected(false);
        check("renamed", !search.naming && root.file.length === 2 && root.file[1].name === "Two halves");
        act("Two halves", "rename");
        search.cancelNaming();
        check("given up", !search.naming && search.query === "" && root.file[1].name === "Two halves");
        search.setQuery("Two halves");
        act("Two halves", "delete");
        check("deleted, and gone from the rows", root.file.length === 1 && root.row("Two halves") === undefined && search.open);
        // Until Search closes, a row brings it back as it was.
        const id = search.keptCommands.gone?.id ?? "";
        const back = search.items.find(i => i.command === "kept.back");
        check("a way back: " + JSON.stringify(back), back !== undefined && back.title === "Bring Back “Two halves”" && !back.keyed);
        search.activate(back, false);
        check("back, as it was: " + JSON.stringify(root.file), root.file.length === 2 && root.file[1].id === id && root.file[1].name === "Two halves" && root.file[1].steps.length === 2 && search.open);
        check("and the way back is gone", root.row("Bring Back “Two halves”") === undefined && root.row("Two halves") !== undefined);
        act("Two halves", "delete");
        // Its name was taken meanwhile: two commands never have one.
        const name = to => {
            search.setQuery(root.file[0].name);
            act(root.file[0].name, "rename");
            search.setQuery(to);
            search.activateSelected(false);
        };
        const before = root.file[0].name;
        name("Two halves");
        search.setQuery("Two halves");
        search.activate(search.items.find(i => i.command === "kept.back"), false);
        check("not back under a name that is taken: " + JSON.stringify(root.file) + search.clipNotice, root.file.length === 1 && root.file[0].name === "Two halves"
            && search.keptCommands.gone !== null && search.clipNotice === "“Two halves” is already a command");
        name(before);
        search.hide();
        check("Search closed: the deletion stays", search.keptCommands.gone === null && root.file.length === 1);
        search.show("Two halves");
        check("with no way back", !search.items.some(i => i.command === "kept.back"));
        search.hide();
        when("the file to be written", () => !search.commandStore.writing, () => finish());
    }

    function read(): void {
        check("the file is read", root.file.length === 3);
        // An app that is gone: the whole list stays undone, its first step included.
        search.show("gone");
        press("Gone app");
        check("a missing app is said", search.open && search.clipNotice.startsWith("Can’t run: the app is not installed") && !Settings.dark);
        // A window of an app that an earlier step opens is no obstacle.
        search.setQuery("open and place");
        press("Open and place");
        check("it runs", !search.open);
        when("its end", () => Settings.dark, () => finish());
    }

    Component.onCompleted: {
        // Not the Ollama of the computer that runs the test: its rows would join the results.
        search.localModel.enabled = false;
        Steps.windows = fakeWindows;
        Steps.tiling = fakeTiling;
        // Not what the hour says.
        Settings.setAppearance("light");
        when("the file", () => search.commandStore.status !== "loading" && !Settings.dark, () => ({make: make, read: read, bad: bad, keys: keys, itself: itself})[Quickshell.env("KEEP_PART")]());
    }

    // The keys the person gave commands: each runs one without Search, or Search says why not.
    function keys(): void {
        check("the file of the shortcuts is read", SessionConfig.commandKeys("kept.a") === "Super+Ctrl+W" && SessionConfig.commandKeys("kept.b") === "");
        search.show("work");
        search.selected = search.items.findIndex(i => i.title === "Work mode");
        check("the actions", search.openActions() && search.actionList.some(a => a.id === "shortcut" && a.shortcut === "Super+Ctrl+W"));
        search.closeActions();
        search.hide();
        // One that has none is not run, whoever asks.
        search.ipc.run("kept.b");
        search.ipc.run("sys.appearance");
        search.ipc.run("nothing of that name");
        check("no keys, no run", search.byKey === null && !search.open);
        search.ipc.run("script.open-folder");
        check("nor a script, even one that is not listed yet", search.byKey === null);
        locked();
    }

    // The lock and a password sheet refuse a key, but never one that locks; and what ends the session only while the lock is sure.
    function locked(): void {
        SessionState.sheetOpen = true;
        search.ipc.run("kept.a");
        check("nothing under a password sheet", search.byKey === null);
        search.ipc.run("sys.lock");
        when("a lock under a password sheet", () => root.locks === 1, () => {
            SessionState.sheetOpen = false;
            SessionState.locked = true;
            SessionState.lockConfirmed = false;
            search.ipc.run("kept.a");
            check("nothing while the lock is not sure", search.byKey === null);
            check("but what ends the session, as by hand", !search.refusesKey("sys.restart") && !search.refusesKey("sys.shutdown") && !search.refusesKey("sys.logout"));
            search.ipc.run("sys.lock");
            when("a lock while the lock is not sure", () => root.locks === 2, () => {
                SessionState.lockConfirmed = true;
                check("nor that under the lock", search.refusesKey("sys.restart") && !search.refusesKey("sys.lock"));
                SessionState.locked = false;
                run();
            });
        });
    }

    function run(): void {
        search.ipc.run("kept.a");
        when("the list of the kept command", () => Settings.dark, () => {
            check("Search stayed closed", !search.open);
            Settings.setAppearance("light");
            when("the light appearance", () => !Settings.dark, () => missing());
        });
    }

    function missing(): void {
        search.ipc.run("kept.c");
        when("what is missing", () => search.open, () => {
            check("a missing app is said by its key too", search.clipNotice.startsWith("Can’t run: the app is not installed"));
            search.hide();
            // No model: Search says so once it has waited.
            search.ipc.run("text.summarize");
            when("the end of the wait", () => search.open, () => {
                check("a command that cannot run now is said by its name", search.clipNotice === "“Summarize” can’t run now");
                search.hide();
                question();
            });
        });
    }

    // Keep as a Command… asks for a name: Search opens for it.
    function question(): void {
        Steps.run([{action: "appearance", value: "dark"}]);
        when("a list to keep", () => Settings.dark && Steps.goOn === null && Steps.last.length === 1, () => {
            search.ipc.run("sys.keep");
            when("the name to be asked", () => search.open && search.naming, () => {
                search.cancelNaming();
                search.setQuery("work");
                act("Work mode", "rename");
                search.setQuery("Focus time");
                search.activateSelected(false);
                when("the new name in the shortcuts", () => SessionConfig.commandName("kept.a") === "Focus time", () => {
                    check("with its keys", SessionConfig.commandKeys("kept.a") === "Super+Ctrl+W");
                    search.setQuery("focus");
                    // Settings adds a line, and a command has another name before the shell has seen it, while the shell still reads its own last change.
                    SessionConfig.renameCommands({"kept.c": "Gone"});
                    settingsFile.reload();
                    settingsFile.setText(settingsFile.text().replace("return {\n", "return {\n  { \"Mail\", \"XF86Mail\", \"SUPER + ALT + M\" },\n"));
                    SessionConfig.renameCommands({"kept.c": "Gone app"});
                    check("a line written since is kept", SessionConfig.ownShortcuts.some(c => c.description === "Mail") && SessionConfig.commandName("kept.c") === "Gone app");
                    act("Focus time", "delete");
                    check("its keys wait for Search to close, as it can come back", SessionConfig.commandKeys("kept.a") === "Super+Ctrl+W");
                    search.hide();
                    when("its keys to be free", () => SessionConfig.commandName("kept.a") === "", () => {
                        check("the others stay", SessionConfig.commandKeys("kept.c") !== "" && SessionConfig.ownShortcuts.some(c => c.description === "Files"));
                        when("the files to be written", () => !search.commandStore.writing, () => finish());
                    });
                });
            });
        });
    }

    // What runs without the person (docs/specs/keep.md section 4), at hours that are given.
    readonly property var auto: automatic

    // As shell.qml has it: beside Search, which comes and goes.
    ByItself {
        id: automatic
    }

    // Wednesday 30 December 2026, 08:30.
    readonly property double morning: new Date(2026, 11, 30, 8, 30).getTime()
    readonly property string said: "Monday to Friday at " + Appearance.timeText(new Date(morning))

    function notices(): var {
        return Notifications.history.filter(e => e.summary.indexOf("by itself") >= 0 || e.summary.indexOf("did not run") >= 0);
    }

    function at(ms: double): void {
        auto.last = morning - 60000;
        auto.look(ms);
    }

    function itself(): void {
        check("the file is read: " + search.commandStore.invalidReason, root.file.length === 4 && auto.timed.length === 0 && auto.held === "");
        search.show("evening");
        check("a command without a time has one line", search.items[0].title === "Evening" && search.items[0].subtitle === "Dark Appearance");
        act("Evening", "when");
        check("the field asks when", search.naming && search.timing && search.query === "" && search.items.length === 1 && search.items[0].title.startsWith("Type a time"));
        search.activateSelected(false);
        check("nothing, no time", search.timing && root.file[0].when === undefined);
        search.setQuery("when it rains");
        check("what is not a time is said: " + search.items[0].title, search.items[0].title.startsWith("Not understood"));
        search.activateSelected(false);
        check("and changes nothing", search.timing && root.file[0].when === undefined);
        search.setQuery("weekdays at 8:30");
        check("what is understood is said: " + search.items[0].title, search.items[0].title === "Run “Evening”: " + said);
        search.activateSelected(false);
        check("kept: " + JSON.stringify(root.file[0]), !search.naming && JSON.stringify(root.file[0].when) === JSON.stringify({at: "08:30", days: [1, 2, 3, 4, 5]}));
        check("read on its row: " + search.items[0].subtitle, search.query === "Evening" && search.items[0].subtitle === said + " · Dark Appearance");
        check("the minute is held", auto.held === "minute");
        auto.last = 5;
        WallTicker.minute = new Date(0);
        check("and looked at when it comes", auto.last > 5);
        search.setQuery("automation");
        check("what runs by itself is found together", row("Evening") !== undefined && row("Front") === undefined);
        search.setQuery("evening");
        act("Evening", "when");
        check("the time comes back to be changed", search.query === said && search.items[0].title === "Run “Evening”: " + said);
        search.cancelNaming();
        search.setQuery("front");
        search.selected = search.items.findIndex(i => i.title === "Front");
        check("a list for the window in front has no time", search.openActions() && !search.actionList.some(a => a.id === "x:when"));
        search.closeActions();
        search.setQuery("evening");
        act("Evening", "rename");
        search.setQuery("Night");
        search.activateSelected(false);
        check("another name, the same time", root.file[0].name === "Night" && root.file[0].when !== undefined);
        search.hide();

        SessionState.locked = true;
        at(morning + 50);
        check("nothing under the lock", !Settings.dark && Steps.goOn === null && notices().length === 0);
        SessionState.locked = false;
        at(morning + 40);
        check("not made up for after it", !Settings.dark);
        at(morning + 86400000 + 90000);
        check("nor after a sleep", !Settings.dark && notices().length === 0);
        at(morning + 3 * 86400000 + 50);
        check("not on a Saturday", !Settings.dark);
        auto.ran = {};
        at(morning + 50);
        when("its hour", () => Settings.dark && notices().length === 1, () => {
            const n = notices()[0];
            check("a notice says so: " + n.summary + " " + n.body, n.summary === "“Night” ran by itself" && n.body === "Dark Appearance. Click to undo.");
            Notifications.internalActions[n.key]();
            when("its undo", () => !Settings.dark, () => {
                at(morning + 60);
                check("once for each time", !Settings.dark && notices().length === 1);
                itsTurn();
            });
        });
    }

    // Under a password sheet, then in the middle of a list of the person's that waits for a window: it waits for their end.
    function itsTurn(): void {
        SessionState.sheetOpen = true;
        auto.ran = {};
        at(morning + 50);
        check("nothing under a password sheet", !Settings.dark && auto.going === null && auto.waiting.length === 1);
        const theirs = () => {};
        Steps.goOn = theirs;
        SessionState.sheetOpen = false;
        after(200, () => {
            check("nor in the middle of a list of the person’s, which goes on", !Settings.dark && Steps.goOn === theirs && auto.waiting.length === 1);
            SessionState.locked = true;
            SessionState.locked = false;
            check("a lock meanwhile lets it go", auto.waiting.length === 0);
            auto.ran = {};
            at(morning + 50);
            check("(there again)", auto.waiting.length === 1);
            Steps.goOn = null;
            when("its turn", () => Settings.dark && notices().length === 2, () => {
                check("once", auto.waiting.length === 0 && auto.going === null);
                Settings.setAppearance("light");
                when("the light appearance", () => !Settings.dark, displays);
            });
        });
    }

    function displays(): void {
        const here = ["eDP-1"], more = ["eDP-1", "DP-1"];
        check("the displays there were are known from the start", auto.before.length > 0 && auto.before.join() === Screens.names.join());
        auto.settled(here);
        auto.settled([]);
        auto.settled(here);
        check("one in the place of another, or all of them asleep, starts nothing", auto.going === null && !Settings.dark);
        auto.settled(more);
        when("the command of a display, and the one that cannot run", () => Settings.dark && notices().length === 4, () => {
            const gone = notices().find(n => n.summary === "“Gone app” did not run");
            check("what is missing is said: " + JSON.stringify(notices().map(n => n.summary)), gone !== undefined && gone.body.startsWith("Can’t run: the app is not installed"));
            check("and nothing of it ran", notices().some(n => n.summary === "“Desk” ran by itself"));
            auto.settled(here);
            check("a display that goes starts nothing of theirs", auto.going === null && auto.waiting.length === 0);
            search.show("desk");
            act("Desk", "stop");
            check("stopped", root.file[2].name === "Desk" && root.file[2].when === undefined && search.items[0].subtitle === "Dark Appearance, Open Settings: Sound" && search.open);
            search.setQuery("night");
            act("Night", "stop");
            search.hide();
            check("no time, no minute held", auto.held === "");
            when("the file to be written", () => !search.commandStore.writing, () => finish());
        });
    }

    function bad(): void {
        check("the whole file is refused", search.commandStore.status === "invalid" && root.file.length === 0);
        Steps.run([{action: "appearance", value: "dark"}]);
        when("the list to end", () => Settings.dark, () => {
            search.show("keep");
            press("Keep as a Command…");
            search.setQuery("Mine");
            search.activateSelected(false);
            check("nothing is written over it", search.naming && search.clipNotice === "Your commands could not be read, so nothing was changed");
            finish();
        });
    }
}
