pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.platform
import qs.search
import qs.services

// The menus of the application Search opened over, on the REAL Search and the real MenuBridge, against a stand-in for the bridge
// (tests/shell/search_menu.sh). No compositor here: the probe says which window has the keyboard. Prints "search-menu: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var until: null
    property string waited: ""
    property int ticks: 0

    function check(name: string, ok: bool): void {
        if (!ok)
            failures.push(name + " [" + JSON.stringify([search.open, search.query, search.selected, search.groups.map(g => [g.id, g.title, g.items.map(i => i.title + " | " + i.subtitle)]), search.clipNotice]).slice(0, 900) + "]");
    }

    function when(name: string, cond: var, then: var): void {
        waited = name;
        until = {cond: cond, then: then};
        ticks = 0;
    }

    function finish(): void {
        console.log(failures.length === 0 ? "search-menu: PASS" : "search-menu: FAIL " + failures.join("; "));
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

    function menus(): var {
        return search.items.filter(i => i.kind === "menu");
    }

    function said(): string {
        return menus().map(i => i.title + " | " + i.subtitle).join("; ");
    }

    function pick(title: string): void {
        search.selected = search.items.findIndex(i => i.title === title);
        search.activateSelected(false);
    }

    Component.onCompleted: when("the bridge", () => MenuBridge.connected && MenuBridge.helloSent, () => over("1a", places))

    function places(): void {
        check("an empty field lists nothing", search.open && menus().length === 0);
        // With the keyboard in Search no window may be active: the menu bar and Search keep the menus.
        MenuBridge.updateFocus();
        check("the menus stay while Search is open", MenuBridge.window === "1a" && MenuBridge.menus.length === 3);
        search.setQuery("s");
        check("nor does one letter", menus().length === 0);
        search.setQuery("snail");
        check("the commands, their place, their shortcut and their state", said() === "Snail Mode | Edit · On; New Snail | File; Find Snail… | Edit · Ctrl+Shift+F; Lock the Snails | Edit");
        check("one is the best result, the others are in their group", search.groups.map(g => g.id).slice(0, 2).join(" ") === "top menus" && search.groups[1].title === "Menus" && search.selected === 0);
        search.selected = search.items.findIndex(i => i.title === "Snail Mode");
        check("its action", search.openActions() && search.actionList.map(a => a.text).join(" ") === "Choose");
        search.closeActions();
        // Settings > Search > Commands off: none of these.
        search.showCommands = false;
        search.setQuery("snai");
        check("not without the commands", menus().length === 0);
        search.showCommands = true;
        search.setQuery("divorce");
        check("a file the application names is on its row", said() === "secret divorce letter.odt | File › Open Recent");
        search.setQuery("lock");
        check("a command of the computer comes first", search.items.length > 1 && search.items[0].title === "Lock Screen" && said() === "Lock the Snails | Edit");
        search.setQuery("close");
        const row = menus().find(i => i.title === "Close Tab");
        check("a command to choose", row !== undefined);
        search.setQuery("rename tab");
        pick("Rename Tab");
        check("Search closes", !search.open && MenuBridge.pendingActivation !== "" && MenuBridge.window === "1a");
        // The editor numbers its menus again, and has one tab less.
        when("the choice to leave", () => MenuBridge.pendingActivation === "", () => over("1a", () => again(row)));
    }

    function again(row: var): void {
        search.setQuery("close tab");
        check("what is gone is not listed", menus().length === 0);
        search.activate(row, false);
        check("nor chosen from an old row", search.open && search.clipNotice === "This command is no longer in the menus" && MenuBridge.pendingActivation === "");
        search.setQuery("snail");
        search.selected = search.items.findIndex(i => i.title === "Snail Mode");
        // The menus come again while Search shows them: the selection stays on its command.
        MenuBridge.handleLine(JSON.stringify({type: "menu", window: "1a", revision: 90, items: [{id: 500, type: "standard", label: "Edit", submenu: true, children: [
            {id: 501, type: "standard", label: "Snail Trail"}, {id: 502, type: "standard", label: "Snail Mode", "toggle-type": "checkmark", "toggle-state": 0}]}]}));
        check("the rows follow the menus, the selection its command", said() === "Snail Trail | Edit; Snail Mode | Edit · Off" && search.items[search.selected].title === "Snail Mode");
        // Menus of another window are not those of the window Search opened over.
        FocusReturn.previous = {address: "0x3c", workspaceId: 1, gen: FocusReturn.generation};
        check("another window's menus are not listed", menus().length === 0);
        search.hide();
        over("2b", electron);
    }

    function electron(): void {
        search.setQuery("water the snails");
        check("nothing before the application filled its menu", menus().length === 0);
        when("the menu that was asked", () => menus().length > 0, () => {
            check("then its command", said() === "Water the Snails | Garden");
            search.setQuery("water");
            search.setQuery("wat");
            search.setQuery("water the snails");
            pick("Water the Snails");
            when("the choice to leave", () => MenuBridge.pendingActivation === "", finish);
        });
    }
}
