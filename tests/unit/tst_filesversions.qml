pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import "../../apps/files/qml"
import "../../apps/files/qml/Versions.js" as Versions

// Previous Versions (apps/files/qml/VersionsWindow.qml, Versions.js; ADR-0104, docs/specs/files.md "Previous versions") over a stand-in of
// FilesApp.versions: what it asks the program, what the buttons act on, and the words for each answer.
TestCase {
    id: test
    name: "FilesVersions"
    when: windowShown
    width: 300
    height: 200

    QtObject {
        id: fakeVersions
        property var pictureBytes: 1000
        property int last: 0
        property var calls: []
        property var canceled: []
        property var here: []
        signal answered(int id, var answer)

        function ask(call: var): int {
            last++;
            calls = calls.concat([Object.assign({id: last}, call)]);
            return last;
        }
        function versions(path: string): int { return ask({verb: "versions", path: path}); }
        function contents(d: string, s: string, path: string, here: string): int { return ask({verb: "list", d: d, s: s, path: path, here: here}); }
        function take(d: string, s: string, path: string): int { return ask({verb: "fetch", d: d, s: s, path: path}); }
        function put(request: var): int { return ask({verb: "put", request: request}); }
        function picture(file: string): int { return ask({verb: "picture", file: file}); }
        function cancel(id: int): void { canceled = canceled.concat([id]); }
        function present(path: string): bool { return here.indexOf(path) >= 0; }
        function urlOf(path: string): url { return "file://" + path; }
        function of(verb: string): var { return calls.filter(c => c.verb === verb); }
        function reply(verb: string, answer: var): void {
            const all = of(verb);
            answered(all[all.length - 1].id, answer);
        }
    }

    QtObject {
        id: fakeApp
        property var versions: fakeVersions
        property string homePath: "/home/ada"
        property string titlebarDoubleClick: "zoom"
        property bool canMinimize: true
        property var focusWindow: null
        property var glanced: []
        function formatSize(n: real): string { return n + " B"; }
        function glance(urls: var): void { glanced = glanced.concat(urls); }
    }

    QtObject {
        id: fakeBrowser
        property var shown: null
        function revealFile(url: url, folder: url): void { shown = [decodeURI(url), decodeURI(folder)]; }
    }

    Component {
        id: maker
        VersionsWindow {
            app: fakeApp
            browser: fakeBrowser
        }
    }

    readonly property var destinations: [{id: "s", name: "Cloud", kind: "s3", reason: ""}, {id: "d", name: "Blue disk", kind: "disk", reason: ""}]

    function version(taken, places, more) {
        return Object.assign({taken: taken, modified: taken - 5000, type: "file", size: 12, current: false,
                              places: places.map(p => ({destination: p, snapshot: p + taken, path: "/old/ada/notes.txt"}))}, more || {});
    }

    function init() {
        fakeVersions.calls = [];
        fakeVersions.canceled = [];
        fakeVersions.here = ["/home/ada/notes.txt", "/home/ada/Work"];
        fakeApp.glanced = [];
        fakeBrowser.shown = null;
    }

    function find(parent, name) {
        for (let i = 0; i < parent.children.length; i++) {
            if (parent.children[i].objectName === name)
                return parent.children[i];
            const deeper = find(parent.children[i], name);
            if (deeper)
                return deeper;
        }
        return null;
    }

    function make(path, name) {
        const win = createTemporaryObject(maker, test, {path: path, name: name});
        verify(win);
        return {win: win, at: n => { const i = find(win.contentItem, n); verify(i, n); return i; }};
    }

    function test_logic() {
        compare(Versions.firstShown([]), 0);
        compare(Versions.firstShown([{current: true}]), 0);
        compare(Versions.firstShown([{current: true}, {}]), 1);
        compare(Versions.firstShown([{current: false}, {}]), 0);
        // A disk before a server, else the first.
        compare(Versions.source(version(9, ["s", "d"]), test.destinations).destination, "d");
        compare(Versions.source(version(9, ["s"]), test.destinations).destination, "s");
        compare(Versions.source(null, []), null);
        compare(Versions.placeNames(version(9, ["d", "s"]), test.destinations), ["Cloud", "Blue disk"]);
        compare(Versions.silent([{reason: ""}, {name: "x", reason: "absent"}]).map(d => d.name), ["x"]);
        compare([Versions.join("/a", []), Versions.join("/a", ["b", "c"]), Versions.join("/", ["b"])], ["/a", "/a/b/c", "/b"]);
        compare([Versions.nameOf("/a/b"), Versions.parentOf("/a/b"), Versions.parentOf("/a")], ["b", "/a", "/"]);
    }

    // Every version has its dash, the newest at the end; past `room` the line follows the date shown.
    function test_dashes() {
        compare(Versions.dashes(5, 0, 21), {from: 0, count: 5, current: 4});
        compare(Versions.dashes(5, 4, 21), {from: 0, count: 5, current: 0});
        for (let index = 0; index < 60; index++) {
            const d = Versions.dashes(60, index, 21);
            compare(d.count, 21);
            verify(d.current >= 0 && d.current < 21, index);
            verify(d.from >= 0 && d.from + 21 <= 60, index);
            compare(Versions.indexOfDash(60, d.from, d.current), index);
        }
    }

    function test_aFile() {
        const t = make("/home/ada/notes.txt", "notes.txt");
        verify(t.at("versionsState").visible);
        verify(t.at("versionsState").busy);
        fakeVersions.reply("versions", {ok: true, destinations: test.destinations, versions: [version(9000, ["d"], {current: true}), version(6000, ["s", "d"]), version(3000, ["s"])]});
        verify(!t.at("versionsState").visible);
        compare(t.win.index, 1, "the newest that is not the current one");
        // Its picture is taken by itself, from the disk.
        compare(fakeVersions.of("fetch").length, 1);
        compare([fakeVersions.of("fetch")[0].d, fakeVersions.of("fetch")[0].s, fakeVersions.of("fetch")[0].path], ["d", "d6000", "/old/ada/notes.txt"]);
        verify(t.at("versionsPlaces").text.indexOf("Cloud, Blue disk") >= 0);
        verify(t.at("versionsPlaces").text.indexOf("2 of 3") >= 0);
        verify(t.at("versionsPlaces").text.indexOf("From") < 0);
        t.win.versions = t.win.versions.map(v => Object.assign({}, v, {from: "moss"}));
        verify(t.at("versionsPlaces").text.indexOf("From “moss”") >= 0, "a version that only another computer has");
        compare(t.at("versionsDates").current, 1);
        // Glance waits for the copy, then shows it.
        t.at("versionsGlance").clicked();
        compare(fakeApp.glanced.length, 0);
        fakeVersions.reply("fetch", {ok: true, file: "/cache/x/notes.txt"});
        compare(fakeApp.glanced.map(String), ["file:///cache/x/notes.txt"]);
        compare(fakeVersions.of("picture")[0].file, "/cache/x/notes.txt");

        // Restore Beside.
        compare(t.at("versionsRestore").text, "Restore Beside");
        t.at("versionsRestore").clicked();
        compare(fakeVersions.of("put")[0].request, {destination: "d", snapshot: "d6000", path: "/old/ada/notes.txt", target: "/home/ada/notes.txt", taken: 6000, mode: "beside"});
        verify(!t.at("versionsRestore").enabled, "one at a time");
        t.at("versionsOlder").clicked();
        compare(t.win.index, 1, "the date stays while a version is put back");
        fakeVersions.reply("put", {ok: true, path: "/home/ada/notes (2026).txt", trashed: false});
        verify(t.at("versionsMessage").text.indexOf("notes (2026).txt") >= 0);
        verify(t.at("versionsShow").visible);
        t.at("versionsShow").clicked();
        compare(fakeBrowser.shown, ["file:///home/ada/notes (2026).txt", "file:///home/ada"]);

        // Replace: the version put back is the current one afterwards.
        t.at("versionsReplace").clicked();
        compare(fakeVersions.of("put")[1].request.mode, "replace");
        fakeVersions.reply("put", {ok: true, path: "/home/ada/notes.txt", trashed: true});
        verify(t.at("versionsMessage").text.indexOf("Trash") >= 0);
        compare(t.win.versions.map(v => v.current), [false, true, false]);
        verify(!t.at("versionsRestore").enabled, "nothing to restore any more");
        verify(!t.at("versionsReplace").enabled);
    }

    function test_nothingIsReplacedWhenTheTrashRefuses() {
        const t = make("/home/ada/notes.txt", "notes.txt");
        fakeVersions.reply("versions", {ok: true, destinations: test.destinations, versions: [version(6000, ["d"])]});
        verify(!t.at("versionsDates").visible, "one version has no line");
        t.at("versionsReplace").clicked();
        fakeVersions.reply("put", {ok: false, reason: "trash"});
        verify(t.at("versionsMessage").text.indexOf("nothing was replaced") >= 0);
        verify(!t.at("versionsShow").visible);
        verify(t.at("versionsReplace").enabled, "it can be tried again");
    }

    // A large file is not read before it is asked for; a date left behind is not waited for.
    function test_largeAndLate() {
        const t = make("/home/ada/notes.txt", "notes.txt");
        fakeVersions.reply("versions", {ok: true, destinations: test.destinations, versions: [version(6000, ["d"], {size: 1001}), version(3000, ["d"])]});
        compare(fakeVersions.of("fetch").length, 0);
        t.at("versionsOlder").clicked();
        compare(fakeVersions.of("fetch").length, 1);
        const late = fakeVersions.of("fetch")[0].id;
        t.at("versionsNewer").clicked();
        verify(fakeVersions.canceled.indexOf(late) >= 0);
        fakeVersions.answered(late, {ok: true, file: "/cache/late"});
        compare(t.win.file, "");
        // A failure is told only to who asked.
        t.at("versionsGlance").clicked();
        fakeVersions.reply("fetch", {ok: false, reason: "offline"});
        compare(t.at("versionsMessage").text, "The server doesn’t answer.");
    }

    function test_aFolder() {
        const t = make("/home/ada/Work", "Work");
        const dir = (taken) => ({taken: taken, modified: 0, type: "dir", size: 0, current: false, places: [{destination: "d", snapshot: "d" + taken, path: "/old/ada/Work"}]});
        fakeVersions.reply("versions", {ok: true, destinations: test.destinations, versions: [dir(9000), dir(5000)]});
        compare(t.win.index, 0);
        compare([fakeVersions.of("list")[0].s, fakeVersions.of("list")[0].path, fakeVersions.of("list")[0].here], ["d9000", "/old/ada/Work", "/home/ada/Work"]);
        verify(t.at("versionsFolderState").busy);
        fakeVersions.here = fakeVersions.here.concat(["/home/ada/Work/sub", "/home/ada/Work/a.txt"]);
        fakeVersions.reply("list", {ok: true, items: [{name: "sub", folder: true, missing: false, icon: "", size: 0}, {name: "a.txt", folder: false, missing: false, icon: "", size: 3},
                                                     {name: "lost.txt", folder: false, missing: true, icon: "", size: 4}]});
        compare(t.at("versionsList").count, 3);
        verify(!t.at("versionsGlance").enabled, "a folder is not glanced at");
        // Nothing picked: the folder itself.
        compare(t.win.target, "/home/ada/Work");
        verify(t.at("versionsMessage").text.indexOf("with the items added since") > 0, "what Replace takes away with a folder");
        // The one that is gone only comes back.
        t.win.pick(2);
        verify(t.win.gone);
        compare(t.at("versionsRestore").text, "Restore");
        verify(!t.at("versionsReplace").visible);
        t.at("versionsRestore").clicked();
        compare(fakeVersions.of("put")[0].request, {destination: "d", snapshot: "d9000", path: "/old/ada/Work/lost.txt", target: "/home/ada/Work/lost.txt", taken: 9000, mode: "beside"});
        fakeVersions.here = fakeVersions.here.concat(["/home/ada/Work/lost.txt"]);
        fakeVersions.reply("put", {ok: true, path: "/home/ada/Work/lost.txt", trashed: false});
        compare(t.at("versionsMessage").text, "“lost.txt” is back.");
        compare(t.win.items[2].missing, false);
        compare(t.win.picked, 2);
        compare(t.at("versionsRestore").text, "Restore Beside");
        // Into the folder, then another date: still inside it.
        t.win.enter(0);
        compare(fakeVersions.of("list")[1].path, "/old/ada/Work/sub");
        compare(fakeVersions.of("list")[1].here, "/home/ada/Work/sub");
        compare(t.at("versionsTrail").text, "Work › sub");
        t.at("versionsOlder").clicked();
        compare([fakeVersions.of("list")[2].s, fakeVersions.of("list")[2].path], ["d5000", "/old/ada/Work/sub"]);
        fakeVersions.reply("list", {ok: true, items: []});
        compare(t.at("versionsFolderState").text, "Nothing here at that time");
        t.at("versionsUp").clicked();
        compare(fakeVersions.of("list")[3].path, "/old/ada/Work");
    }

    // The home folder as a whole is Settings' business.
    function test_theHomeFolder() {
        fakeVersions.here = ["/home/ada"];
        const t = make("/home/ada", "ada");
        fakeVersions.reply("versions", {ok: true, destinations: test.destinations, versions: [{taken: 9000, modified: 0, type: "dir", size: 0, places: [{destination: "d", snapshot: "d1", path: "/old/ada"}]}]});
        verify(!t.at("versionsRestore").enabled);
        fakeVersions.reply("list", {ok: true, items: [{name: "b.txt", folder: false, missing: true, icon: "", size: 3}]});
        t.win.pick(0);
        verify(t.at("versionsRestore").enabled);
        compare(t.win.target, "/home/ada/b.txt");
    }

    function test_keys() {
        const t = make("/home/ada/Work", "Work");
        const dir = (taken) => ({taken: taken, modified: 0, type: "dir", size: 0, places: [{destination: "d", snapshot: "d" + taken, path: "/old/ada/Work"}]});
        fakeVersions.reply("versions", {ok: true, destinations: test.destinations, versions: [dir(9000), dir(5000)]});
        t.win.requestActivate();
        tryVerify(() => t.win.active);
        keyClick(Qt.Key_Left);
        compare(t.win.index, 1, "older");
        keyClick(Qt.Key_Left);
        compare(t.win.index, 1);
        keyClick(Qt.Key_Right);
        compare(t.win.index, 0);
        fakeVersions.reply("list", {ok: true, items: [{name: "sub", folder: true, missing: false, icon: "", size: 0}, {name: "a.txt", folder: false, missing: false, icon: "", size: 3}]});
        keyClick(Qt.Key_Down);
        compare(t.win.picked, 0);
        keyClick(Qt.Key_Return);
        compare(t.win.inside, ["sub"], "into the folder");
        fakeVersions.reply("list", {ok: true, items: [{name: "c.txt", folder: false, missing: false, icon: "", size: 3}]});
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Space);
        compare(fakeVersions.of("fetch")[0].path, "/old/ada/Work/sub/c.txt");
        keyClick(Qt.Key_Backspace);
        compare(t.win.inside, []);
        verify(fakeVersions.canceled.indexOf(fakeVersions.of("fetch")[0].id) >= 0);
    }

    function test_nothingAndRefusals_data() {
        return [
            {tag: "none yet", answer: {ok: true, versions: [], destinations: [{id: "d", name: "Blue disk", kind: "disk", reason: ""}]}, text: "No previous version", detail: "leave out"},
            {tag: "disk away", answer: {ok: true, versions: [], destinations: [{id: "d", name: "Blue disk", kind: "disk", reason: "absent"}]}, text: "No previous version", detail: "“Blue disk” can’t be read now. Its disk isn’t connected."},
            {tag: "outside", answer: {ok: false, reason: "outside"}, text: "The versions can’t be shown", detail: "home folder"},
            {tag: "vault", answer: {ok: false, reason: "vault"}, text: "The versions can’t be shown", detail: "Vault"}
        ];
    }
    function test_nothingAndRefusals(row) {
        const t = make("/home/ada/notes.txt", "notes.txt");
        fakeVersions.reply("versions", row.answer);
        const state = t.at("versionsState");
        verify(state.visible);
        compare(state.text, row.text);
        verify(state.detail.indexOf(row.detail) >= 0, state.detail);
        const before = fakeVersions.of("versions").length;
        state.actionTriggered();
        compare(fakeVersions.of("versions").length, before + 1, "Try Again");
        verify(state.busy);
    }

    // A place that did not answer is named beside the versions of the others.
    function test_aSilentPlace() {
        const t = make("/home/ada/notes.txt", "notes.txt");
        fakeVersions.reply("versions", {ok: true, versions: [version(6000, ["d"])], destinations: [{id: "s", name: "Cloud", kind: "s3", reason: "offline"}, test.destinations[1]]});
        compare(t.at("versionsSilent").text, "The versions in “Cloud” aren’t shown. The server doesn’t answer.");
    }

    function test_closingDropsWhatIsAsked() {
        const t = make("/home/ada/notes.txt", "notes.txt");
        const id = fakeVersions.of("versions")[0].id;
        t.win.close();
        verify(fakeVersions.canceled.indexOf(id) >= 0);
    }
}
