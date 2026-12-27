pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Grassfield.Ui
import qs.platform
import qs.search
import qs.services

// Say and the menus of the application in front (ADR-0094 D-14; docs/specs/say.md section 5) on the REAL Search, its LocalModel, curl and MenuBridge, against
// stand-ins for Ollama and for the menu bridge (tests/shell/search_say_menu.sh). No compositor here: the probe says which window has the keyboard.
// Prints "search-say-menu: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var until: null
    property string waited: ""
    property int ticks: 0

    function check(name: string, ok: bool): void {
        if (!ok)
            failures.push(name + " " + JSON.stringify([search.open, search.detail]));
    }

    function when(name: string, cond: var, then: var): void {
        waited = name;
        until = {cond: cond, then: then};
        ticks = 0;
    }

    function finish(): void {
        console.log(failures.length === 0 ? "search-say-menu: PASS" : "search-say-menu: FAIL " + failures.join("; "));
        Qt.exit(failures.length === 0 ? 0 : 1);
    }

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            // An error in a step leaves no condition behind: it is a failure too.
            const u = root.until ?? {cond: () => false};
            if (++root.ticks > 300) {
                root.until = null;
                root.check("waited in vain for " + root.waited, false);
                root.finish();
            } else if (u.cond()) {
                root.until = null;
                u.then();
            }
        }
    }

    Search {
        id: search
        showApps: false
        showRecents: false
        showDocuments: false
        showSettings: false
    }

    // Opens Search over the window `address`, which had the keyboard and whose menus the bar shows.
    function over(address: string, then: var): void {
        MenuBridge.handlePluginEvent(JSON.stringify({v: "gfc/1", type: "appmenu", address: address, service: ":1.7", path: "/MenuBar", pid: 42}));
        search.show("");
        FocusReturn.previous = {address: "0x" + address, workspaceId: 1, gen: FocusReturn.generation};
        MenuBridge.setWindow(address);
        when("the menus of " + address, () => MenuBridge.itemsWindow === address, then);
    }

    // Says `text` through its row, as Return does, then goes on once the last answer is there.
    function say(text: string, then: var): void {
        search.setQuery(text);
        const row = search.items.find(i => i.kind === "say");
        check("a row for: " + text, row !== undefined);
        search.activate(row, false);
        when("an answer to: " + text, () => search.detail !== null && search.detail.state !== "waiting", then);
    }

    // The line was there long enough to be read.
    function read(then: var): void {
        const from = Date.now();
        when("the time to read", () => Date.now() - from > Tokens.panelAlertArmMs + 50, then);
    }

    function shows(name: string, state: string, text: string, message: string, actions: string): void {
        const d = search.detail;
        check(name, d !== null && d.state === state && d.text === text && d.message === message && d.actions.map(a => a.id).join(" ") === actions);
    }

    readonly property string nothing: "Search can’t do all of this, and no single command in the menus of the app in front does."

    Component.onCompleted: {
        search.localModel.wanted = "qwen3.5:4b";
        when("the bridge", () => MenuBridge.connected && MenuBridge.helloSent, () => over("1a", () => when("a model", () => search.localModel.model === "qwen3.5:4b", Quickshell.env("SAY_MENU_SHIPPED") === "1" ? shipped : states)));
    }

    // The list of models as it ships: a sentence that the closed list cannot do ends there.
    function shipped(): void {
        say("stop the snails", () => {
            check("the closed list only: " + JSON.stringify(search.detail), search.detail.state === "done" && search.detail.message.startsWith("Search can’t do all of this. It sets ") && search.detail.actions.map(a => a.id).join() === "ask");
            finish();
        });
    }

    function states(): void {
        say("stop the snails", () => {
            shows("the command, its place and what it does", "done", "• Edit › Snail Mode (can’t be undone)", "It is on now: running this turns it off.", "run");
            search.runDetailAction("run");
            check("a Return as it comes chooses nothing", search.open && MenuBridge.pendingActivation === "");
            const kept = MenuBridge.items;
            const mode = (kind, on) => MenuBridge.handleLine(JSON.stringify({type: "menu", window: "1a", revision: 80, items: [{id: 500, type: "standard", label: "Edit", submenu: true, children: [
                {id: 501, type: "standard", label: "Snail Mode", "toggle-type": kind, "toggle-state": on}]}]}));
            mode("checkmark", 0);
            say("stop the snails", () => {
                shows("one that is off", "done", "• Edit › Snail Mode (can’t be undone)", "It is off now: running this turns it on.", "run");
                mode("radio", 1);
                say("stop the snails", () => {
                    shows("the choice in use", "done", "• Edit › Snail Mode (can’t be undone)", "It is already the one in use.", "run");
                    MenuBridge.items = kept;
                    say("dark and quit", none);
                });
            });
        });
    }

    function none(): void {
        shows("nothing in the menus either", "done", "", nothing, "ask");
        say("leave the garden", () => {
            shows("a command that is not in the menus is refused", "failed", "", "The model’s answer can’t be used, so nothing was run.", "ask");
            say("open the letter", () => {
                shows("a file the application names, on this computer only", "done", "• File › Open Recent › secret divorce letter.odt (can’t be undone)", "Nothing has changed yet.", "run");
                say("dark mode please", () => {
                    shows("what Search does itself is not looked for in the menus", "done", "• Dark Appearance", "Nothing has changed yet.", "run");
                    places();
                });
            });
        });
    }

    // "Side by side" can be about the window, or about what is in it.
    function places(): void {
        say("two tabs side by side", () => {
            shows("the application does it", "done", "• Tabs › Rename Tab (can’t be undone)", "Nothing has changed yet.", "run");
            say("this window on the left", () => {
                shows("it does not: the window is placed, as far as this computer can", "done", "• Move Window: Left (not on this computer now)", "Nothing runs until every line can.", "");
                say("zqx on the left", () => {
                    shows("a window that is named is not looked for in the menus", "done", "• No app is called “zqx”", "Nothing runs until every line can.", "");
                    slow();
                });
            });
        });
    }

    function slow(): void {
        search.setQuery("never answered in menus");
        search.activate(search.items.find(i => i.kind === "say"), false);
        when("the second request", () => search.detail !== null && search.detail.message === "Looking in the menus of the app in front…", () => {
            check("it waits, with Stop", search.detail.state === "waiting" && search.detail.actions.map(a => a.id).join() === "stop");
            read(() => {
                search.runDetailAction("stop");
                shows("stopped", "done", "", "Stopped", "again");
                say("close the tab", stale);
            });
        });
    }

    function stale(): void {
        shows("a command to choose", "done", "• Tabs › Close Tab (can’t be undone)", "Nothing has changed yet.", "run");
        // The menus come again without it while the line is read.
        const kept = MenuBridge.items;
        MenuBridge.handleLine(JSON.stringify({type: "menu", window: "1a", revision: 90, items: [{id: 500, type: "standard", label: "Tabs", submenu: true, children: [
            {id: 501, type: "standard", label: "Rename Tab"}, {id: 12, type: "standard", label: "Close Every Tab"}]}]}));
        read(() => {
            search.runDetailAction("run");
            shows("one whose menu changed is refused", "failed", "• Tabs › Close Tab (can’t be undone)", "This command is no longer in the menus", "again");
            check("and not chosen", search.open && MenuBridge.pendingActivation === "");
            MenuBridge.items = kept;
            search.runDetailAction("run");
            check("nor by a second Return, even once it is back", search.open && MenuBridge.pendingActivation === "");
            say("close the tab", () => read(() => {
                SessionState.locked = true;
                check("a lock forgets it", !search.open && search.detail === null);
                SessionState.locked = false;
                search.runDetailAction("run");
                check("so it is never chosen", MenuBridge.pendingActivation === "");
                over("1a", () => say("rename the tab", chosen));
            }));
        });
    }

    function chosen(): void {
        shows("the last one", "done", "• Tabs › Rename Tab (can’t be undone)", "Nothing has changed yet.", "run");
        read(() => {
            search.runDetailAction("run");
            check("Search closes for the application", !search.open && MenuBridge.pendingActivation !== "");
            when("the choice to leave", () => MenuBridge.pendingActivation === "", () => {
                search.show("");
                FocusReturn.previous = {address: "0x3c", workspaceId: 1, gen: FocusReturn.generation};
                say("stop the snails", () => {
                    shows("no menus: nothing more is asked", "done", "", "Search can’t do all of this. It sets the appearance, the volume, media, Calm and Night Light, opens an app or a page of Settings, and places windows.", "ask");
                    finish();
                });
            });
        });
    }
}
