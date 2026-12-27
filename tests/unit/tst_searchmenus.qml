import QtQuick
import QtTest
import "../../shell/search/Menus.js" as Menus
import "../../shell/platform/MenuBridge.js" as Bridge

// The menus of the active application in Search's results (shell/search/Menus.js; docs/specs/command-palette.md, slices M2 and M3).
TestCase {
    name: "SearchMenus"

    // Read as the shell reads what the bridge sends, so that its limits and its cleaning hold here.
    function tree(items) {
        return Bridge.parseBridgeLine(JSON.stringify({type: "menu", window: "1a", revision: 1, items: items})).items;
    }

    property int last: 0
    function item(label, extra) {
        return Object.assign({id: ++last, type: "standard", label: label, enabled: true, visible: true}, extra);
    }
    function menu(label, children, extra) {
        return item(label, Object.assign({submenu: true, children: children}, extra));
    }

    function editor() {
        return tree([
            menu("File", [item("New"), item("Open…", {shortcut: [["Control", "O"]]}), menu("Open Recent", [item("letter to Anna.odt"), item("Clear List")]), {id: 900, type: "separator"}, item("Close", {enabled: false}), item("Quit", {visible: false})]),
            menu("Edit", [item("Find…", {shortcut: [["Control", "F"], ["F3"]]}), item("Find Next"), item("Replace…"), menu("Case", [item("Uppercase")])]),
            menu("View", [item("Word Wrap", {"toggle-type": "checkmark", "toggle-state": 1}), item("Icon Border", {"toggle-type": "checkmark", "toggle-state": 0}), item("Small", {"toggle-type": "radio", "toggle-state": 0}),
                item("Large", {"toggle-type": "radio", "toggle-state": 1})]),
            menu("Tools", [], {enabled: false}),
            item("Donate")
        ]);
    }

    function names(list) {
        return list.map(c => c.path.concat([c.label]).join("/"));
    }

    function test_commands() {
        const list = Menus.commands(editor());
        compare(names(list), ["File/New", "File/Open…", "File/Open Recent/letter to Anna.odt", "File/Open Recent/Clear List", "Edit/Find…", "Edit/Find Next", "Edit/Replace…", "Edit/Case/Uppercase",
            "View/Word Wrap", "View/Icon Border", "View/Small", "View/Large"], "no separator, nothing disabled or hidden, no title, no title that opens nothing");
        compare(list[1].shortcut, [["Control", "O"]]);
        compare(list.map(c => c.on), [null, null, null, null, null, null, null, null, true, false, null, true], "a choice that is not the one in use says nothing");
        compare(Menus.commands([]), []);
        compare(Menus.commands(null), []);
        // What is in a menu that is hidden or disabled is too, and two that read the same are one.
        compare(names(Menus.commands(tree([menu("A", [item("One")], {visible: false}), menu("B", [item("Two")], {enabled: false}), menu("C", [item("Three"), item("Three"), item("")])]))), ["C/Three"]);
    }

    function test_unfilled() {
        const t = tree([menu("File", []), menu("Edit", [menu("Recent", [])]), menu("Hidden", [], {visible: false}), menu("Off", [], {enabled: false}), item("Donate")]);
        compare(Menus.unfilled(t, []), [t[0].id], "a title of the bar, never a submenu, a hidden one or a disabled one");
        compare(Menus.unfilled(t, [t[0].id]), [], "once");
        compare(Menus.unfilled(null, []), []);
        // An application that numbers its empty titles again at each answer is not asked for ever.
        const asked = [];
        for (let turn = 0; turn < 9; turn++)
            asked.push(...Menus.unfilled(tree(Array(7).fill(0).map(() => menu("Title", []))), asked));
        compare(asked.length, 20);
    }

    function test_match_data() {
        return [
            {tag: "one letter", q: "f", want: []},
            {tag: "nothing", q: "  ", want: []},
            {tag: "the start of its label", q: "find", want: ["Edit/Find…", "Edit/Find Next"]},
            {tag: "all of it first", q: "Find…", want: ["Edit/Find…", "Edit/Find Next"]},
            {tag: "a word of it", q: "next", want: ["Edit/Find Next"]},
            {tag: "in the middle of a word", q: "on", want: []},
            {tag: "its place alone", q: "edit", want: []},
            {tag: "its whole place alone", q: "edit case", want: []},
            {tag: "its place and its label", q: "edit find", want: ["Edit/Find…", "Edit/Find Next"]},
            {tag: "in any order", q: "next edit", want: ["Edit/Find Next"]},
            {tag: "a word too many", q: "edit find zebra", want: []},
            {tag: "case", q: "WORD wr", want: ["View/Word Wrap"]},
            {tag: "one that is disabled", q: "close", want: []}
        ];
    }

    function test_match(data) {
        const found = Menus.match(Menus.commands(editor()), data.q);
        compare(names(found), data.want);
        verify(found.every((c, i) => c.score >= 50 && (i === 0 || c.score <= found[i - 1].score)));
    }

    function test_accentsAndHowMany() {
        const list = Menus.commands(tree([menu("Édition", Array(40).fill(0).map((x, i) => item("Copier " + (i + 1))).concat([item("Déplacer à l’arrière"), item("Copier")]))]));
        compare(names(Menus.match(list, "arriere")), ["Édition/Déplacer à l’arrière"]);
        compare(names(Menus.match(list, "edition deplacer")), ["Édition/Déplacer à l’arrière"]);
        compare(names(Menus.match(list, "copier")), ["Édition/Copier", "Édition/Copier 1", "Édition/Copier 2", "Édition/Copier 3", "Édition/Copier 4"], "the exact one first, then in their order");
    }

    // Return does the same thing whatever window is in front, unless the menus have a better name for the words.
    function test_first_data() {
        return [
            {tag: "nothing else", score: 65, app: 0, other: 0, want: true},
            {tag: "an application by its description", score: 65, app: 45, other: 0, want: true},
            {tag: "an application by its name", score: 100, app: 50, other: 0, want: false},
            {tag: "save: a screen saver", score: 100, app: 0, other: 65, want: true},
            {tag: "lock: Lock Screen", score: 100, app: 0, other: 80, want: false},
            {tag: "the same", score: 65, app: 0, other: 65, want: false},
            {tag: "none", score: 0, app: 0, other: 0, want: false}
        ];
    }

    function test_first(data) {
        compare(Menus.first(data.score, data.app, data.other), data.want);
    }

    // A row is known by its place and its label: an application can number its commands again.
    function test_still() {
        const wanted = Menus.key(Menus.commands(editor()).find(c => c.label === "Find Next"));
        const now = editor();
        const found = Menus.still(now, wanted);
        compare(names([found]), ["Edit/Find Next"]);
        compare(found.id, now[1].children[1].id, "the number it has now");
        now[1].children[1].enabled = false;
        compare(Menus.still(now, wanted), null, "disabled since");
        now[1].children[1].enabled = true;
        now[1].label = "Modify";
        compare(Menus.still(now, wanted), null, "elsewhere now");
        compare(Menus.still([], wanted), null);
    }

    // As many commands as Kate gives once all its menus are filled (docs/specs/command-palette.md, "M1 report").
    function test_time() {
        const big = tree(Array(12).fill(0).map((x, i) => menu("Menu " + i, Array(113).fill(0).map((y, j) => item("Command " + i + " number " + j)))));
        let t = Date.now();
        const list = Menus.commands(big);
        const read = Date.now() - t;
        verify(list.length > 1000, "" + list.length);
        t = Date.now();
        for (let i = 0; i < 20; i++)
            Menus.match(list, "number 11");
        verify(read < 200 && (Date.now() - t) / 20 < 16, read + " ms, then " + (Date.now() - t) / 20 + " ms a key");
        console.info("menus", list.length, "commands,", read, "ms, then", (Date.now() - t) / 20, "ms a key");
    }
}
