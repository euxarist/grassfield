import QtQuick
import QtTest
import "../../ui/Grassfield/Ui/WorkGroupRules.js" as Rules
import "../../ui/Grassfield/Ui/SettingsContract.js" as Contract

// Work groups (docs/specs/profiles.md): the group of an app, the person's word, and the desktop a window goes to.
TestCase {
    name: "WorkGroups"

    function test_theGroupOfAnApp_data() {
        return [
            {tag: "editor", app: "code", categories: ["TextEditor", "Development", "IDE"], exec: "code", group: "development"},
            {tag: "terminal", app: "com.mitchellh.ghostty", categories: ["System", "TerminalEmulator"], exec: "ghostty", group: "development"},
            {tag: "browser", app: "chromium", categories: ["Network", "WebBrowser"], exec: "chromium", group: "research"},
            {tag: "mail", app: "org.gnome.Geary", categories: ["Network", "Email", "Office"], exec: "geary", group: "communication"},
            {tag: "web app", app: "WhatsApp", categories: [], exec: "omarchy-launch-webapp https://web.whatsapp.com/", group: "communication"},
            {tag: "office", app: "libreoffice-calc", categories: ["Office", "Spreadsheet"], exec: "libreoffice --calc", group: "administration"},
            {tag: "monitor", app: "btop", categories: ["System", "Monitor", "ConsoleOnly"], exec: "btop", group: "administration"},
            {tag: "drawing", app: "org.inkscape.Inkscape", categories: ["Graphics", "VectorGraphics"], exec: "inkscape", group: "creation"},
            {tag: "video cutting", app: "org.kde.kdenlive", categories: ["AudioVideo", "AudioVideoEditing"], exec: "kdenlive", group: "creation"},
            {tag: "film", app: "mpv", categories: ["AudioVideo", "Video"], exec: "mpv", group: "leisure"},
            {tag: "game", app: "org.supertuxkart", categories: ["Game"], exec: "supertuxkart", group: "leisure"},
            {tag: "ours", app: "org.grassfield.Files", categories: ["System", "FileManager"], exec: "grassfield-files", group: "none"},
            {tag: "nothing said", app: "thing", categories: ["Utility"], exec: "thing", group: "none"},
            {tag: "a name inside a word is not the name", app: "heyday", categories: [], exec: "heyday", group: "none"},
            {tag: "no list", app: "thing", categories: undefined, exec: undefined, group: "none"}
        ];
    }

    function test_theGroupOfAnApp(data) {
        compare(Rules.usualGroup(data.app, data.categories, data.exec), data.group);
    }

    function test_thePersonsWordComesFirst() {
        const usual = Rules.usualGroup("chromium", ["WebBrowser"], "chromium");
        const own = Rules.withGroup([], "chromium", "development", usual);
        compare(own, [{app: "chromium", group: "development"}]);
        compare(Rules.groupOf(own, "chromium", ["WebBrowser"], ""), "development");
        compare(Rules.groupOf(Rules.withGroup(own, "chromium", "none", usual), "chromium", ["WebBrowser"], ""), "none");
        compare(Rules.withGroup(own, "chromium", "research", usual), [], "the usual group needs no rule");
        compare(Rules.withGroup(own, "chromium", "elsewhere", usual), own);
    }

    function test_theListIsReadClean() {
        compare(Contract.validate("windows.groups.apps", [{app: "a", group: "none"}]), "");
        for (const bad of ["x", [{app: "a"}], [{app: "a/b", group: "none"}], [{app: "a", group: "x"}], [{app: "a", group: "none", exec: "x"}], [{app: "a", group: "none"}, {app: "a", group: "leisure"}]])
            verify(Contract.validate("windows.groups.apps", bad) !== "", JSON.stringify(bad));
        compare(Contract.normalize("windows.groups.apps", [{app: "a", group: "none"}, null, {app: "a", group: "leisure"}, {app: "b", group: "x"}]), [{app: "a", group: "none"}]);
        compare(Contract.DEFAULTS["windows.groups.auto"], false);
    }

    function test_whereAWindowGoes() {
        // The first of its group, alone on its desktop: that desktop is the group's.
        compare(Rules.destination("development", 1, {}, [1], 0), {desktop: 1});
        // With others there, a new one.
        compare(Rules.destination("development", 1, {}, [1], 2), {fresh: true});
        // The group's desktop is known.
        compare(Rules.destination("development", 1, {development: 3}, [1, 3], 2), {desktop: 3});
        compare(Rules.destination("development", 3, {development: 3}, [1, 3], 2), null, "it is there already");
        // It went away meanwhile.
        compare(Rules.destination("development", 1, {development: 3}, [1], 2), {fresh: true});
        // Alone, on the desktop of another group.
        compare(Rules.destination("research", 3, {development: 3}, [1, 3], 0), {fresh: true});
        compare(Rules.destination("none", 1, {}, [1], 0), null);
        compare(Rules.destination("strange", 1, {}, [1], 0), null);
    }

    // Every window at once: as few move as possible, a group with a desktop keeps it, and a desktop is one group's only.
    function test_everyWindowAtOnce() {
        const w = (key, group, where) => ({key: key, group: group, where: where});
        compare(Rules.plan([], {}, [1], 2), {moves: [], homes: {}});
        const mixed = [w("a", "development", 1), w("b", "research", 1), w("c", "research", 1), w("d", "none", 1), w("e", "development", 2)];
        const p = Rules.plan(mixed, {}, [1, 2], 3);
        compare(p.homes, {development: 2, research: 1}, "each where it is the most numerous");
        compare(p.moves, [{key: "a", from: 1, to: 2}]);
        const again = Rules.plan(mixed.map(x => x.key === "a" ? w("a", "development", 2) : x), p.homes, [1, 2], 3);
        compare(again.moves, [], "sorted, nothing moves any more");
        const crowded = Rules.plan([w("a", "development", 1), w("b", "research", 1), w("c", "leisure", 1)], {}, [1], 5);
        compare(crowded.homes, {development: 1, research: 5, leisure: 6});
        compare(Rules.plan([w("a", "development", 1)], {development: 4}, [1, 4], 5).moves, [{key: "a", from: 1, to: 4}]);
        compare(Rules.plan([w("a", "development", 1)], {development: 9}, [1], 2).homes, {development: 1}, "a desktop that is gone is nobody's");
    }

    function test_theKeptDesktops() {
        const homes = {development: {desktop: 2, word: "Development"}, research: {desktop: 3, word: ""}};
        compare(Rules.stored(JSON.stringify({v: 1, homes: homes})), homes);
        for (const text of ["", "null", "[]", "{}", '{"v":1,"homes":null}', '{"v":2,"homes":{"research":{"desktop":3,"word":""}}}'])
            compare(Rules.stored(text), {}, text);
        compare(Rules.stored('{"v":1,"homes":{"development":{"desktop":2,"word":"a"},"research":{"desktop":2,"word":"b"},"leisure":{"desktop":-1,"word":""},"creation":{"desktop":4},"other":{"desktop":5,"word":""}}}'),
            {development: {desktop: 2, word: "a"}});
    }
}
