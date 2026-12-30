pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.platform
import qs.search
import qs.services

// Calling somebody from the REAL Search, with the real Connect against a stand-in for its service (tests/shell/search_call.sh). Prints
// "search-call: PASS" or the failures.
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
        console.log(failures.length === 0 ? "search-call: PASS" : "search-call: FAIL " + failures.join("; "));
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

    function calls(): var {
        return search.items.filter(i => i.kind === "call");
    }

    function said(): string {
        return calls().map(i => i.title + " | " + i.subtitle).join("; ");
    }

    function press(): void {
        search.activateSelected(false);
    }

    Component.onCompleted: when("the phone", () => Connect.callers.length === 1, () => {
        search.show("");
        search.setQuery("e");
        check("nothing for one letter", calls().length === 0);
        search.setQuery("ewa");
        when("the people", () => calls().length === 3, named);
    })

    // A name: its rows are there, and Return calls nobody until one is chosen.
    function named(): void {
        check("who, which number and which phone", said() === "Call Ewa Mensah | +237699123456 \u00b7 Pixel 9; Call Ewald | 699000001 \u00b7 Pixel 9; Call Ewald | 699000002 \u00b7 Pixel 9");
        check("in a group of their own, not the best result", search.groups.map(g => g.title).indexOf("Calls") >= 0 && search.groups[0].id !== "top");
        check("none is chosen for the person", search.selected < 0 || search.items[search.selected].kind !== "call");
        press();
        check("Return calls nobody", search.open);
        search.setQuery("ewal");
        check("those who still go with the words stay at once", calls().length === 2);
        search.setQuery("ewa");
        when("them again", () => calls().length === 3, () => {
            search.selected = search.items.findIndex(i => i.kind === "call");
            check("its action", search.openActions() && search.actionList.map(a => a.text).join(" ") === "Call");
            search.closeActions();
            press();
            check("Search closes", !search.open);
            asked();
        });
    }

    // "Call Ewald": the first one is the answer.
    function asked(): void {
        search.show("");
        search.setQuery("call ewald");
        when("the one asked for", () => calls().length === 2, () => {
            check("is the best result", search.groups[0].id === "top" && search.selected === 0 && search.items[0].number === "699000001");
            press();
            numbers();
        });
    }

    function numbers(): void {
        search.show("");
        search.setQuery("2026");
        check("a year is no number to call", calls().length === 0);
        search.setQuery("maman");
        when("a nickname", () => calls().length === 1, digits);
    }

    function digits(): void {
        check("a nickname finds its person", said() === "Call Ama | +33611299900 \u00b7 Pixel 9");
        search.setQuery("06 12 34 56 78");
        check("a number is, and Return does not call it", said() === "Call 0612345678 | Pixel 9" && (search.selected < 0 || search.items[search.selected].kind !== "call"));
        search.setQuery("call *21*0612345678#");
        check("a code is not", calls().length === 0);
        search.showCommands = false;
        search.setQuery("call 0612345678");
        check("nothing without the commands", calls().length === 0);
        search.showCommands = true;
        search.setQuery("call 112");
        when("the second phone", () => calls().length === 3, () => {
            check("each phone can call it, before whoever has these digits", said() === "Call 112 | Pixel 9; Call 112 | iPhone; Call Ama | +33611299900 \u00b7 Pixel 9" && search.selected === 0);
            search.selected = search.items.findIndex(i => i.phone === "AA:BB:CC:DD:EE:10");
            press();
            when("the phones to go", () => Connect.callers.length === 0, () => {
                search.show("");
                search.setQuery("call ewa");
                check("nobody can be called without a phone", calls().length === 0);
                check("nobody is chosen in their place", search.selected < 0 || search.items[search.selected].kind !== "call");
                finish();
            });
        });
    }
}
