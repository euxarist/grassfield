pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import qs.lib
import qs.services

// TestDesk is the harness's own singleton, staged into the services (services/TestDesk.qml); qmllint reads the shipped module.
// qmllint disable unqualified

// Profiles and work groups as the shell runs them (docs/specs/profiles.md). Steps:
//   a  a profile chosen: what it sets, the notice, the settings and the kept file; turned off: everything back, but what the person changed
//   b  the camera starts one after a while and ends it after a while; the person's no lasts as long as the cause
//   c  the lock: nothing starts nor ends; the unlock catches up. A Mise en place opens only when the person chose
//   d  chosen and edited in Settings; one that is removed ends
//   e  work groups: a window alone keeps its desktop and names it; another group gets a new one and the view goes with the window in front
//   f  a dialog, a pinned window, an app without a group, a window while a Mise en place opens: all stay
//   g  a group's desktop left empty goes, one the person renamed stays the group's; every window sorted, and back
// Prints "profiles: PASS" or FAIL and the first failure.
ShellRoot {
    id: root

    property string failure: ""
    property int step: 0
    property var words: []
    // With `change`, the staged settings' own (profiles.sh).
    readonly property var store: Settings

    function check(cond: bool, what: string): void {
        console.info("profiles: " + (cond ? "ok " : "BAD ") + what);
        if (!cond && root.failure === "")
            root.failure = what;
    }
    function same(a: var, b: var, what: string): void {
        root.check(JSON.stringify(a) === JSON.stringify(b), what + (JSON.stringify(a) === JSON.stringify(b) ? "" : ": " + JSON.stringify(a) + ", expected " + JSON.stringify(b)));
    }
    function wait(ms: int): void {
        root.step++;
        tick.interval = ms;
        tick.restart();
    }
    function calls(): string {
        const out = TestDesk.calls.filter(c => c !== "refresh").join("; ");
        TestDesk.calls = [];
        return out;
    }
    function edit(id: string, changes: var): void {
        root.store.change("profiles.list", ProfileRules.changed(Settings.profilesList, id, changes));
    }

    Connections {
        target: Profiles
        function onSaid(text: string, symbol: string): void {
            root.words.push(text + "/" + symbol);
        }
    }
    Connections {
        target: WorkGroups
        function onSaid(text: string, symbol: string): void {
            root.words.push(text + "/" + symbol);
        }
    }

    FileView {
        id: kept
        printErrors: false
        blockLoading: true
    }
    function file(name: string): var {
        kept.path = "";
        kept.path = Mode.stateDir + "/" + name;
        try {
            return JSON.parse(kept.text());
        } catch (e) {
            return null;
        }
    }

    // A step that threw never comes to the end.
    Timer {
        interval: 30000
        running: true
        onTriggered: {
            console.info("profiles: FAIL stopped at step " + root.step);
            Qt.quit();
        }
    }

    Timer {
        id: tick
        interval: 100
        running: true
        onTriggered: {
            switch (root.step) {
            case 0:
                if (!Settings.loaded) {
                    tick.restart();
                    return;
                }
                Profiles.ready = true;
                WorkGroups.ready = true;
                root.check(Profiles.applied === "" && Profiles.list.length === 4, "nothing is on at first, and there are four");
                Settings.setAppearance("light");
                root.edit("work", {calm: "on", apps: ["Mail"], appearance: "dark", awake: true, dock: true, set: "set-1", wallpaper: {source: "color", color: "#112233"}});
                root.wait(100);
                return;
            case 1:
                root.check(Profiles.pick("work"), "a profile is chosen");
                root.same([Settings.calmOn, Settings.appearance, StayAwake.on, Settings.wallpaper.source, Settings.wallpaper.color, Settings.profilesActive], [true, "dark", true, "color", "#112233", "work"], "it sets what it says");
                root.same(Profiles.allowedApps, ["Mail"], "its apps are let through Calm");
                root.same(root.words, ["Profile: Work/briefcase"], "a word says so");
                root.same(root.calls(), "set set-1", "its Mise en place opens");
                // The person's own doing, while it is on.
                Settings.setAppearance("auto");
                Settings.setDockPinned(["one"]);
                root.wait(400);
                return;
            case 2: {
                const f = root.file("profile.json");
                root.check(f !== null && f.applied === "work" && f.held.calm.before === false, "what was before is kept in a file");
                root.words = [];
                root.check(Profiles.pick(""), "and it is turned off");
                root.same([Settings.calmOn, Settings.appearance, StayAwake.on, Settings.wallpaper.source, Settings.profilesActive], [false, "auto", false, "builtin", ""], "all comes back, but what the person changed");
                root.check(JSON.stringify(Settings.dockPinned) !== JSON.stringify(["one"]), "the Dock too");
                root.same(Profiles.allowedApps, [], "and Calm's own list alone");
                root.same(root.words, ["Profile Work is off/briefcase"], "a word says so too");
                Profiles.pick("work");
                root.same(Settings.dockPinned, ["one"], "the Dock arranged during a profile is the profile's");
                Profiles.pick("");
                root.check(!Profiles.pick("nobody"), "one that does not exist is not chosen");
                root.calls();
                root.words = [];
                // b
                root.edit("meeting", {camera: true, set: "set-2"});
                TestDesk.camera = ["App"];
                root.wait(80);
                return;
            }
            case 3:
                root.same(Profiles.applied, "", "the camera counts only after a while");
                root.wait(300);
                return;
            case 4:
                root.same([Profiles.applied, Profiles.byItself, Settings.calmOn], ["meeting", true, true], "then its profile starts by itself");
                root.same(root.calls(), "", "without opening an app");
                TestDesk.camera = [];
                root.wait(80);
                return;
            case 5:
                root.same(Profiles.applied, "meeting", "a camera off for a moment ends nothing");
                TestDesk.camera = ["App"];
                root.wait(300);
                return;
            case 6:
                root.same(Profiles.applied, "meeting", "it is the same meeting");
                Profiles.pick("");
                root.same([Profiles.applied, Settings.calmOn], ["", false], "the person turns it off");
                root.wait(300);
                return;
            case 7:
                root.same(Profiles.applied, "", "it does not come back while the camera is in use");
                TestDesk.camera = [];
                root.wait(300);
                return;
            case 8:
                TestDesk.camera = ["App"];
                root.wait(300);
                return;
            case 9:
                root.same(Profiles.applied, "meeting", "but it does the next time");
                // c
                SessionState.locked = true;
                TestDesk.camera = [];
                root.wait(300);
                return;
            case 10:
                root.same(Profiles.applied, "meeting", "nothing ends under the lock");
                root.check(!Profiles.pick("work"), "nor is one chosen there");
                SessionState.locked = false;
                root.same(Profiles.applied, "", "the unlock catches up");
                // The network, below the camera.
                root.edit("personal", {network: "Home", calm: "off"});
                TestDesk.networkName = "Home";
                root.wait(100);
                return;
            case 11:
                root.same(Profiles.applied, "personal", "a network starts one");
                Profiles.inMeeting = true;
                root.edit("meeting", {meeting: true});
                root.wait(100);
                return;
            case 12:
                root.same(Profiles.applied, "meeting", "a meeting comes before a place");
                Profiles.inMeeting = false;
                TestDesk.networkName = "";
                root.wait(100);
                return;
            case 13:
                root.same(Profiles.applied, "", "and nothing is left at the end");
                // d
                root.store.change("profiles.active", "development");
                root.wait(100);
                return;
            case 14:
                root.same([Profiles.applied, Settings.calmOn, Settings.windowsGroupsAuto], ["development", true, true], "chosen in Settings");
                root.edit("development", {calm: "leave", appearance: "dark"});
                root.wait(100);
                return;
            case 15:
                root.same([Settings.calmOn, Settings.appearance], [false, "dark"], "edited while it is on, it applies again");
                root.store.change("profiles.list", ProfileRules.removed(Settings.profilesList, "development"));
                root.wait(100);
                return;
            case 16:
                root.same([Profiles.applied, Settings.profilesActive, Settings.appearance, Settings.windowsGroupsAuto], ["", "", "auto", false], "removed, it ends and all comes back");
                // e
                root.calls();
                TestDesk.add("a1", "edit", {});
                root.wait(150);
                return;
            case 17:
                root.same([root.calls(), Object.keys(Settings.desktopNames).length], ["", 0], "off, no window moves and no desktop is named");
                TestDesk.close("a1");
                Settings.setWindowsGroupsAuto(true);
                TestDesk.add("b1", "edit", {known: false});
                root.wait(100);
                return;
            case 18:
                root.same(root.calls(), "", "a window that is not described yet waits");
                TestDesk.at("b1").known = true;
                root.wait(150);
                return;
            case 19:
                root.same([root.calls(), Settings.desktopNames], ["", {"1": "Development"}], "alone on its desktop, it stays and the desktop gets the group's word");
                TestDesk.add("c1", "web", {});
                root.wait(150);
                return;
            case 20:
                root.same([root.calls(), TestDesk.shown, Settings.desktopNames["2"]], ["take c1 2", 2, "Research"], "another group goes to a new desktop, and the view with it");
                TestDesk.add("b2", "edit", {behind: true});
                root.wait(150);
                return;
            case 21:
                root.same([root.calls(), TestDesk.shown], ["move b2 1", 2], "a window behind goes without the view");
                // f
                TestDesk.add("d1", "edit", {parent: TestDesk.at("b1").handle});
                TestDesk.add("d2", "edit", {pinned: true});
                TestDesk.add("d3", "odd", {});
                TestDesk.add("d4", "gone", {});
                root.wait(150);
                return;
            case 22:
                root.same(root.calls(), "", "a dialog, a pinned window and an app without a group stay");
                TestDesk.run = {name: "x"};
                TestDesk.add("d5", "edit", {});
                TestDesk.run = null;
                root.wait(150);
                return;
            case 23:
                root.same(root.calls(), "", "and what a Mise en place opens");
                for (const a of ["d1", "d2", "d3", "d4", "d5"])
                    TestDesk.close(a);
                // g: desktop 1 loses its windows while desktop 2 is shown.
                TestDesk.close("b1");
                TestDesk.close("b2");
                root.wait(250);
                return;
            case 24:
                root.check(Settings.desktopNames["1"] === "Development", "an empty desktop is kept for a moment");
                root.wait(700);
                return;
            case 25:
                root.same([Settings.desktopNames, Object.keys(WorkGroups.homes)], [{"2": "Research"}, ["research"]], "then it goes, with its word");
                TestDesk.tidy(Object.keys(Settings.desktopNames));
                Desktops.rename({id: 2, number: 1, split: false}, "Reading");
                TestDesk.close("c1");
                TestDesk.add("e1", "mail", {});
                root.wait(150);
                return;
            case 26:
                root.same([root.calls(), TestDesk.shown], ["take e1 3", 3], "a renamed desktop stays its group's: another group gets its own");
                root.wait(900);
                return;
            case 27:
                root.same([Settings.desktopNames["2"], WorkGroups.homes.research?.desktop], ["Reading", 2], "empty, it is kept");
                TestDesk.add("e2", "web", {});
                root.wait(150);
                return;
            case 28: {
                root.same(root.calls(), "take e2 2", "and a new window goes there");
                const f = root.file("work-groups.json");
                root.check(f !== null && f.homes.research.desktop === 2 && f.homes.research.word === "Research", "the desktops of the groups are kept in a file");
                Settings.setWindowsGroupsAuto(false);
                TestDesk.add("f1", "edit", {});
                TestDesk.add("f2", "mail", {});
                TestDesk.add("f3", "odd", {});
                root.wait(150);
                return;
            }
            case 29:
                root.same(root.calls(), "", "turned off, nothing moves");
                root.words = [];
                WorkGroups.sort();
                root.same([root.calls(), WorkGroups.canUndo], ["move f1 4; move f2 3", true], "sorted once, each window to its group");
                root.same(root.words, ["2 windows sorted by work group/arrange"], "and it is said");
                WorkGroups.undo();
                root.same([root.calls(), WorkGroups.canUndo], ["move f1 2; move f2 2", false], "and undone");
                SessionState.locked = true;
                WorkGroups.sort();
                root.same(root.calls(), "", "never under the lock");
                console.info("profiles: " + (root.failure === "" ? "PASS" : "FAIL " + root.failure));
                Qt.quit();
            }
        }
    }
}
