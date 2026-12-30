pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/settings/qml" as SettingsQml

// Settings > Profiles, a profile's own pane, and the work groups of Settings > Windows (docs/specs/profiles.md; ADR-0115): what they show and
// the keys they write.
TestCase {
    id: testCase
    name: "SettingsProfiles"
    width: 560
    height: 2400
    visible: true
    when: windowShown

    Component {
        id: storeComponent
        QtObject {
            // The keys Settings knows, as ConfigStore has them; the shell's own ones are in `config` alone.
            property var values: Object.assign({}, SettingsContract.DEFAULTS)
            property var config: ({})
            property int revision: 0
            function value(key: string): var {
                return values[key];
            }
            function set(key: string, v: var): bool {
                testCase.compare(SettingsContract.validate(key, v), "", key);
                const e = {};
                e[key] = v;
                values = Object.assign({}, values, e);
                return true;
            }
        }
    }

    Component {
        id: backendComponent
        QtObject {
            property string configFile: "/home/u/.config/grassfield/grassfield.json"
            property var files: ({})
            property var applicationDirs: ["/usr/share/applications"]
            property string entryLanguage: "en"
            property var currentDesktops: ["Hyprland"]
            signal desktopEntriesRead(string tag, var entries)
            signal finished(string tag, bool ok, string output)
            function readDesktopEntries(dirs: var, tag: string): void {
            }
            function readText(p: string): var {
                return files[p] !== undefined ? {exists: true, ok: true, text: files[p]} : {exists: false, ok: true, text: ""};
            }
        }
    }

    Component {
        id: listComponent
        SettingsQml.ProfilesPage {
            width: 560
            height: 900
        }
    }
    Component {
        id: oneComponent
        SettingsQml.ProfilePage {
            width: 560
            height: 2400
        }
    }
    Component {
        id: windowsComponent
        SettingsQml.WindowsPage {
            width: 560
            height: 2400
        }
    }
    SignalSpy {
        id: spy
    }

    function named(item: Item, name: string, out: var): var {
        const all = out ?? [];
        for (const c of item.children) {
            if (c.objectName === name)
                all.push(c);
            named(c, name, all);
        }
        return all;
    }
    function profileOf(store: var, id: string): var {
        return ProfileRules.find(store.value("profiles.list"), id);
    }

    function test_theListNamesTheFourAndWhatTheyDo() {
        const store = createTemporaryObject(storeComponent, testCase);
        const page = createTemporaryObject(listComponent, testCase, {store: store});
        const rows = named(page, "profileRow");
        compare(rows.map(r => r.title), ["Work", "Development", "Meeting", "Personal"]);
        compare(rows[0].subtitle, "Changes: windows");
        compare(rows[3].subtitle, "Changes nothing yet");
        compare(rows[1].subtitle, "Changes: Calm, windows");
        compare(rows[2].subtitle, "Changes: Calm, stay awake");
        compare(rows[0].valueText, "");
        store.set("profiles.active", "work");
        store.set("profiles.list", ProfileRules.changed(store.value("profiles.list"), "work", {network: "Office", hours: {on: true, days: "weekdays", from: 540, until: 1080}}));
        const again = named(page, "profileRow");
        compare(again[0].valueText, "On");
        verify(/^Starts at set hours and on the network “Office”/.test(again[0].subtitle), again[0].subtitle);
        spy.target = page;
        spy.signalName = "profileRequested";
        spy.clear();
        again[2].clicked();
        compare(spy.signalArguments[0][0], "meeting");
    }

    function test_aProfileIsAddedAndTheFourComeBack() {
        const store = createTemporaryObject(storeComponent, testCase);
        const page = createTemporaryObject(listComponent, testCase, {store: store});
        spy.target = page;
        spy.signalName = "profileRequested";
        spy.clear();
        verify(!named(page, "profileBack")[0].visible, "the four are there");
        named(page, "profileAdd")[0].clicked();
        named(page, "profileAdd")[0].clicked();
        compare(store.value("profiles.list").slice(4).map(p => p.name), ["New Profile", "New Profile 2"]);
        compare(spy.signalArguments[1][0], "own-2");
        store.set("profiles.list", ProfileRules.removed(store.value("profiles.list"), "meeting"));
        verify(named(page, "profileBack")[0].visible);
        named(page, "profileBack")[0].clicked();
        compare(store.value("profiles.list").map(p => p.id), ["work", "development", "personal", "own-1", "own-2", "meeting"]);
    }

    function test_aProfilesPaneWritesItsOwnEntry() {
        const store = createTemporaryObject(storeComponent, testCase);
        const backend = createTemporaryObject(backendComponent, testCase, {files: {"/home/u/.config/grassfield/notification-apps.json": JSON.stringify(["Mail"])}});
        const page = createTemporaryObject(oneComponent, testCase, {store: store, backend: backend, profile: "work"});
        compare(page.title, "Work");
        named(page, "profileOn")[0].toggled(true);
        compare(store.value("profiles.active"), "work");
        named(page, "profileCalm")[0].picked("on");
        compare(profileOf(store, "work").calm, "on");
        store.set("wallpaper.source", "color");
        store.set("wallpaper.color", "#112233");
        named(page, "profileWallpaper")[0].toggled(true);
        compare(profileOf(store, "work").wallpaper, {source: "color", color: "#112233"});
        named(page, "profileHours")[0].toggled(true);
        named(page, "profileCamera")[0].toggled(true);
        compare([profileOf(store, "work").hours.on, profileOf(store, "work").camera], [true, true]);
        compare(profileOf(store, "personal"), ProfileRules.find(SettingsContract.DEFAULTS["profiles.list"], "personal"), "the others are as they were");
        // The network in use, or the one it already has.
        compare(page.networks.length, 1);
        page.networkNow = "Office";
        named(page, "profileNetwork")[0].picked("Office");
        page.networkNow = "Home";
        compare(page.networks.map(n => n.id), ["", "Home", "Office"]);
    }

    // The sets of Mise en Place are the shell's: Settings reads them in the file, and a file without one says so.
    function test_theSetsComeFromTheFile() {
        const store = createTemporaryObject(storeComponent, testCase);
        const backend = createTemporaryObject(backendComponent, testCase);
        const page = createTemporaryObject(oneComponent, testCase, {store: store, backend: backend, profile: "work"});
        const box = named(page, "profileSet")[0];
        compare([page.sets.length, box.enabled], [0, false]);
        store.config = {windows: {sets: [{id: "set-1", name: "Morning", apps: []}, null, {id: 3}]}};
        compare([box.enabled, box.model.map(m => m.id)], [true, ["", "set-1"]]);
        box.picked("set-1");
        compare(profileOf(store, "work").set, "set-1");
        store.config = {windows: {sets: "broken"}};
        compare([page.sets.length, box.enabled], [0, false]);
    }

    function test_aProfileIsRenamedAndRemoved() {
        const store = createTemporaryObject(storeComponent, testCase);
        const backend = createTemporaryObject(backendComponent, testCase);
        const page = createTemporaryObject(oneComponent, testCase, {store: store, backend: backend, profile: "work"});
        page.rename("  Office  ");
        compare([page.title, profileOf(store, "work").name], ["Office", "Office"]);
        page.rename("a\nb");
        compare(page.title, "Office", "a name is one line");
        page.rename("");
        compare(page.title, "Work", "Grassfield's own word comes back");
        spy.target = page;
        spy.signalName = "gone";
        spy.clear();
        named(page, "profileRemove")[0].clicked();
        compare([spy.count, profileOf(store, "work")], [1, null]);
    }

    function test_theGroupOfAnApp() {
        const store = createTemporaryObject(storeComponent, testCase);
        const backend = createTemporaryObject(backendComponent, testCase);
        const page = createTemporaryObject(windowsComponent, testCase, {store: store, backend: backend});
        verify(!named(page, "groupsAdd")[0].visible, "no app is known yet");
        const entry = (id, name, more) => ({file: id + ".desktop", text: "[Desktop Entry]\nType=Application\nName=" + name + "\nExec=" + id + "\n" + more});
        backend.desktopEntriesRead("windows.apps", [entry("web", "Web", "Categories=Network;WebBrowser;\n"), entry("odd", "Odd", ""), entry("org.grassfield.Files", "Files", "Categories=System;\n")]);
        verify(named(page, "groupsAdd")[0].visible);
        named(page, "groupsAuto")[0].toggled(true);
        compare(store.value("windows.groups.auto"), true);
        let offered = null;
        let answer = null;
        page.appPickerRequested.connect((apps, texts, chosen) => {
            offered = apps;
            answer = chosen;
        });
        named(page, "groupsAdd")[0].clicked();
        compare(offered.map(a => a.id).sort(), ["odd", "web"], "never Grassfield's own");
        answer(offered.find(a => a.id === "web"));
        compare(named(page, "groupRow").map(r => r.title), ["Web"]);
        compare(store.value("windows.groups.apps"), [], "in its usual group, it needs no rule");
        page.setGroup("web", "communication");
        compare(store.value("windows.groups.apps"), [{app: "web", group: "communication"}]);
        page.setGroup("web", "research");
        compare(store.value("windows.groups.apps"), []);
        compare(named(page, "groupRow").length, 1, "the row stays under the pointer");
    }
}
