import QtQuick
import QtTest
import "../../ui/Grassfield/Ui/ProfileRules.js" as Rules
import "../../ui/Grassfield/Ui/SettingsContract.js" as Contract

// Profiles (docs/specs/profiles.md): what is kept, what starts one, which one is on, what it changes and what comes back.
TestCase {
    name: "Profiles"

    readonly property var list: Contract.DEFAULTS["profiles.list"]

    function profile(changes: var): var {
        return Object.assign(Rules.blank("own-1", "Mine"), changes);
    }

    function test_theFourThatComeAreValidAndStartNothing() {
        compare(Rules.problem(list), "");
        compare(list.map(p => p.id), ["work", "development", "meeting", "personal"]);
        compare(Contract.validate("profiles.list", list), "");
        compare(Contract.DEFAULTS["profiles.active"], "");
        for (const p of list)
            verify(!p.hours.on && p.network === "" && !p.camera && !p.meeting, p.id + " starts nothing by itself");
        compare(Rules.wanted(list, {now: new Date(2026, 11, 30, 10, 0), network: "Home", camera: true, meeting: true}), "");
    }

    function test_whatIsNotAProfileIsRefusedAndReadPast() {
        const good = profile({calm: "on"});
        for (const bad of [null, "x", {id: "own-1"}, profile({calm: "maybe"}), profile({name: ""}), profile({name: " x"}), profile({name: "a\nb"}), profile({id: "work2"}),
                           profile({id: "own-0"}), profile({hours: {on: true, days: "weekdays", from: 0, until: 1440}}), profile({wallpaper: {source: "file", path: "../x"}}),
                           profile({wallpaper: {source: "online"}}), profile({set: "rm -rf"}), profile({network: "x".repeat(33)}), profile({camera: "yes"}),
                           Object.assign(profile({}), {exec: "sh"})])
            verify(Rules.problem([bad]) !== "", JSON.stringify(bad));
        verify(Rules.problem([good, good]) !== "", "an id is there once");
        verify(Rules.problem(Array.from({length: 13}, (v, i) => Rules.blank("own-" + (i + 1), "P"))) !== "", "twelve at most");
        // A field that does not read leaves the profile without it; what is no profile goes.
        const read = Rules.normalize([{id: "own-1", name: "Mine", calm: "maybe", appearance: "dark", hours: {on: true}, strange: 1}, {id: "x"}, null, good]);
        compare(read.length, 1);
        compare(read[0].calm, "leave");
        compare(read[0].appearance, "dark");
        compare(read[0].hours, {on: true, days: "weekdays", from: 540, until: 1080});
        verify(read[0].strange === undefined);
        compare(Rules.normalize("x"), []);
        compare(Contract.normalize("profiles.list", "x"), list, "not a list: the ones that come");
        compare(Contract.normalize("profiles.list", []), [], "the person removed them all");
        compare(Contract.normalize("profiles.active", "../x"), "");
    }

    function test_theListChanges() {
        const more = Rules.added(list, "Accounts");
        compare(more.length, 5);
        compare(more[4].id, "own-1");
        compare(Rules.added(more, "Two")[5].id, "own-2");
        compare(Rules.added(list, "  "), list, "no name, no profile");
        compare(Rules.changed(list, "work", {calm: "on", id: "other"})[0].id, "work");
        compare(Rules.changed(list, "work", {calm: "on"})[0].calm, "on");
        compare(Rules.changed(list, "work", {calm: "x"}), list, "a value that is none changes nothing");
        compare(Rules.removed(list, "work").length, 3);
        compare(Rules.find(list, "none"), null);
    }

    function test_theHours() {
        const at = (day, h, m) => new Date(2026, 11, day, h, m); // 28 December 2026 is a Monday
        const work = {on: true, days: "weekdays", from: 540, until: 1080};
        verify(Rules.inHours(work, at(28, 9, 0)));
        verify(!Rules.inHours(work, at(28, 8, 59)));
        verify(!Rules.inHours(work, at(28, 18, 0)));
        verify(!Rules.inHours(work, at(27, 10, 0)), "Sunday");
        verify(!Rules.inHours(Object.assign({}, work, {on: false}), at(28, 10, 0)));
        // Over midnight: the day is the one they start on.
        const night = {on: true, days: "weekends", from: 1320, until: 120};
        verify(Rules.inHours(night, at(27, 23, 0)));
        verify(Rules.inHours(night, at(28, 1, 59)), "the night of Sunday");
        verify(!Rules.inHours(night, at(28, 23, 0)));
        verify(!Rules.inHours(night, at(26, 1, 0)), "the night of Friday");
        verify(Rules.inHours({on: true, days: "everyDay", from: 0, until: 0}, at(28, 12, 0)), "the whole day");
    }

    function test_whatHappensNowComesBeforeThePlaceAndTheHour() {
        const now = new Date(2026, 11, 28, 10, 0);
        const own = [profile({id: "work", hours: {on: true, days: "weekdays", from: 540, until: 1080}}), profile({id: "own-2", network: "Home"}), profile({id: "meeting", camera: true, meeting: true})];
        compare(Rules.wanted(own, {now: now, network: "", camera: false, meeting: false}), "work");
        compare(Rules.wanted(own, {now: now, network: "Home", camera: false, meeting: false}), "own-2");
        compare(Rules.wanted(own, {now: now, network: "Home", camera: true, meeting: false}), "meeting");
        compare(Rules.wanted(own, {now: now, network: "Home", camera: false, meeting: true}), "meeting");
        verify(Rules.waitsFor(own, "network") && Rules.waitsFor(own, "camera") && Rules.waitsFor(own, "meeting") && Rules.waitsFor(own, "hours"));
        verify(!Rules.waitsFor(list, "network") && !Rules.waitsFor(list, "camera"));
    }

    function test_thePersonHasTheLastWord() {
        let c = {manual: "", auto: "", dismissed: false};
        c = Rules.withPick(c, "work");
        compare(Rules.active(c), "work");
        c = Rules.withAuto(c, "meeting");
        compare(Rules.active(c), "meeting", "a meeting begins");
        c = Rules.withPick(c, "");
        compare(Rules.active(c), "", "the person said no");
        compare(Rules.active(Rules.withAuto(c, "meeting")), "", "and it does not come back while the meeting lasts");
        c = Rules.withPick(c, "meeting");
        compare(Rules.active(c), "meeting", "unless the person takes it again");
        c = Rules.withAuto(c, "");
        compare(Rules.active(c), "", "the meeting ends: back to what the person last chose");
        c = Rules.withPick(Rules.withAuto(Rules.withPick(c, "work"), "meeting"), "personal");
        compare(Rules.active(Rules.withAuto(c, "")), "personal");
        compare(Rules.active(Rules.withAuto(c, "work")), "work", "another one starts: the no was to the first");
        compare(Rules.pruned({manual: "own-9", auto: "meeting", dismissed: true}, list), {manual: "", auto: "meeting", dismissed: true});
        compare(Rules.pruned({manual: "work", auto: "own-9", dismissed: true}, list), {manual: "work", auto: "", dismissed: false});
    }

    readonly property var before: ({calm: false, groups: false, appearance: "light", wallpaper: {source: "builtin", artwork: "rows", color: "#000000", path: ""}, awake: false, dock: ["a", "b"]})

    function test_aProfileChangesWhatItSaysAndGivesItBack() {
        const p = profile({calm: "on", appearance: "dark", awake: true, wallpaper: {source: "color", color: "#112233"}});
        const on = Rules.turned("", p, {}, {}, before);
        compare(on.set, {calm: true, appearance: "dark", wallpaper: {source: "color", artwork: "rows", color: "#112233", path: ""}, awake: true});
        const now = Object.assign({}, before, on.set);
        const off = Rules.turned("own-1", null, on.held, on.docks, now);
        compare(off.set, {calm: false, appearance: "light", wallpaper: before.wallpaper, awake: false});
        compare(off.held, {});
        // What was so already is not set again, and stays.
        const same = Rules.turned("", profile({appearance: "light"}), {}, {}, before);
        compare(same.set, {});
        compare(Rules.turned("own-1", null, same.held, {}, before).set, {});
    }

    function test_whatThePersonChangedMeanwhileStays() {
        const on = Rules.turned("", profile({calm: "on", appearance: "dark"}), {}, {}, before);
        const now = Object.assign({}, before, on.set, {appearance: "auto"});
        compare(Rules.turned("own-1", null, on.held, {}, now).set, {calm: false}, "the appearance they chose stays");
        // Through a second profile too: the light of before does not come back over their choice.
        const second = Rules.turned("own-1", profile({id: "work", appearance: "dark"}), on.held, {}, now);
        compare(second.set, {appearance: "dark", calm: false});
        compare(Rules.turned("work", null, second.held, {}, Object.assign({}, now, second.set)).set, {appearance: "auto"});
    }

    function test_fromOneProfileToAnotherTheFirstStateIsKept() {
        const on = Rules.turned("", profile({calm: "on", appearance: "dark"}), {}, {}, before);
        const second = Rules.turned("own-1", profile({id: "work", calm: "on"}), on.held, {}, Object.assign({}, before, on.set));
        compare(second.set, {appearance: "light"});
        compare(Rules.turned("work", null, second.held, {}, Object.assign({}, before, {calm: true})).set, {calm: false});
    }

    function test_aDockOfItsOwn() {
        const p = profile({dock: true});
        const first = Rules.turned("", p, {}, {}, before);
        compare(first.set, {}, "the first time it is the Dock there is");
        // The person arranges it: it is the profile's, and the other one comes back.
        const now = Object.assign({}, before, {dock: ["a", "c"]});
        const off = Rules.turned("own-1", null, first.held, first.docks, now);
        compare(off.set, {dock: ["a", "b"]});
        compare(off.docks, {"own-1": ["a", "c"]});
        const again = Rules.turned("", p, {}, off.docks, before);
        compare(again.set, {dock: ["a", "c"]});
        // Straight to another profile with a Dock of its own, seen for the first time: from the person's, not from the first one's.
        const other = Rules.turned("own-1", profile({id: "work", dock: true}), again.held, again.docks, Object.assign({}, before, again.set));
        compare(other.set, {dock: ["a", "b"]});
        compare(other.held.dock.before, ["a", "b"]);
    }

    // The state kept between two runs: anything else reads as none, and what does not read is left out.
    function test_theKeptState() {
        const list = Contract.DEFAULTS["profiles.list"];
        const kept = {v: 1, choice: {manual: "work", auto: "", dismissed: false}, applied: "work", held: {calm: {before: false, set: true}, wallpaper: {before: {source: "builtin", artwork: "rows", color: "#000000", path: ""},
                    set: {source: "color", artwork: "rows", color: "#112233", path: ""}}}, docks: {work: ["a"]}};
        const same = {choice: kept.choice, applied: kept.applied, held: kept.held, docks: kept.docks};
        compare(Rules.stored(JSON.stringify(kept), list), same);
        for (const text of ["", "null", "[]", "{}", JSON.stringify(Object.assign({}, kept, {v: 2})), JSON.stringify(Object.assign({}, kept, {held: null})), JSON.stringify(Object.assign({}, kept, {applied: 3}))])
            compare(Rules.stored(text, list), null, text);
        const odd = Rules.stored(JSON.stringify(Object.assign({}, kept, {held: {calm: {before: "no", set: true}, appearance: {before: "pink", set: "dark"}, awake: {before: false, set: true}, other: {before: 1, set: 2}},
            docks: {work: [1], gone: ["a"], personal: ["b"]}})), list);
        compare([odd.held, odd.docks], [{awake: {before: false, set: true}}, {personal: ["b"]}]);
    }

    function test_theFourComeBack() {
        const four = Contract.DEFAULTS["profiles.list"];
        const own = Rules.added(Rules.removed(four, "personal"), "Mine");
        compare(Rules.withBuiltin(own, four).map(p => p.id), ["work", "development", "meeting", "own-1", "personal"]);
        compare(Rules.withBuiltin(four, four), four);
    }
}
