import QtQuick
import QtTest
import "../../shell/services/WirelessDisplayLogic.js" as Logic
import "../../shell/lib/WirelessOutput.js" as Output

// A wireless display's decisions (docs/specs/wireless-display.md; ADR-0118): what the engine says is checked field by field (a receiver's name comes
// from the network), what it is asked holds the click's choice alone, and Hyprland's requests name one output. The service on a pretend
// engine is tests/shell/wireless_display.sh.
TestCase {
    name: "WirelessDisplay"

    function told(devices, session) {
        return JSON.stringify({event: "state", protocol: 9, devices: devices, session: session === undefined ? null : session, client: "", clients: 1});
    }

    // The engine finds more than displays; those that only play sounds or files are left out, and a television with both ways is one row.
    function test_onlyWhatCanShowADisplay() {
        const said = Logic.read(told([
            {id: "cast-2", name: "Salon", model: "Chromecast", protocol: "chromecast", protocols: ["chromecast", "airplay"]},
            {id: "cast-1", name: "Bureau", model: "Apple TV", protocol: "airplay"},
            {id: "dlna-1", name: "NAS", protocol: "dlna"},
            {id: "sonos-1", name: "Kitchen", protocol: "sonos"},
            {id: "cast-2", name: "Twice", protocol: "chromecast"},
            {id: "", name: "No id", protocol: "chromecast"},
            {id: "cast-3", name: " ", model: "TV 55", protocol: "chromecast"},
            null, "text", 4
        ]));
        compare(said.session, null);
        compare(said.receivers, [
            {id: "cast-1", name: "Bureau", model: "Apple TV", cast: false, airplay: true, mark: ""},
            {id: "cast-2", name: "Salon", model: "Chromecast", cast: true, airplay: true, mark: ""},
            {id: "cast-3", name: "TV 55", model: "TV 55", cast: true, airplay: false, mark: ""}
        ]);
    }

    function test_aNameFromTheNetworkIsBounded() {
        const r = Logic.read(told([{id: "a", name: "<b>TV</b>\n\u202e" + "x".repeat(400), model: 7, protocol: "chromecast"}])).receivers[0];
        verify(r.name.length <= 64, r.name.length);
        verify(!/[\u0000-\u001f\u007f\u202e]/.test(r.name));
        compare(r.name.indexOf("<b>TV</b>"), 0, "shown as it is: every label of it is plain text");
        compare(r.model, "");
        const many = [];
        for (let i = 0; i < 300; i++)
            many.push({id: "d" + i, name: "TV " + i, protocol: "chromecast"});
        compare(Logic.read(told(many)).receivers.length, 32);
        compare(Logic.read(told([{id: "x".repeat(257), name: "TV", protocol: "chromecast"}, {id: "a\nb", name: "TV", protocol: "chromecast"}])).receivers, []);
    }

    // What cast-helper 0.5.0 said of a pretend Chromecast and a pretend Google Home (Avahi, 2026-12-30).
    function test_whatTheEngineSaid() {
        const said = Logic.read('{"devices":[{"id":"chromecast:0123456789abcdef0123456789ab99ee","name":"Enceinte","model":"Google Home","protocol":"chromecast","protocols":["chromecast"]},{"id":"chromecast:0123456789abcdef0123456789ab12cd","name":"Salon","model":"Chromecast","protocol":"chromecast","protocols":["chromecast"]}],"event":"state","noCast":[],"session":null}');
        compare(said.receivers, [{id: "chromecast:0123456789abcdef0123456789ab12cd", name: "Salon", model: "Chromecast", cast: true, airplay: false, mark: ""}]);
        const no = Logic.read('{"code":"missingDependency","detail":"mirroring needs gst-plugin-pipewire, gst-plugins-ugly","event":"error","feature":"mirroring","missing":["gst-plugin-pipewire","gst-plugins-ugly"]}');
        compare([no.reason, no.search, no.missing], ["missing", false, ["gst-plugin-pipewire", "gst-plugins-ugly"]]);
        const search = Logic.read('{"code":"missingDependency","detail":"discovery needs avahi","event":"error","feature":"discovery","missing":["avahi"]}');
        verify(search.search);
    }

    // Two that say the same of themselves are told apart by what the engine tells them apart with.
    function test_twoThatLookTheSame() {
        const marks = list => Logic.read(told(list.map(([id, name, model]) => ({id: id, name: name, model: model, protocol: "chromecast"})))).receivers.map(r => r.name + " " + r.mark).sort();
        compare(marks([["cast:0a-12ab", "TV", "X"], ["cast:0a-99cd", "tv", "x"], ["cast:77", "Salon", "X"]]), ["Salon ", "TV 12AB", "tv 99CD"]);
        compare(marks([["1-abcd", "TV", ""], ["2-abcd", "TV", ""], ["3-ffff", "TV", ""]]), ["TV 1", "TV 2", "TV FFFF"]);
        compare(marks([["\u00e9", "TV", ""], ["\u00e8", "TV", ""]]), ["TV 1", "TV 2"]);
    }

    // What nobody sees is not in a name: two that look the same are told apart, and one of nothing else is the model's.
    function test_whatNobodySees() {
        const unseen = [0x200b, 0x200c, 0x200d, 0x200e, 0x200f, 0x202a, 0x202b, 0x202c, 0x202d, 0x202e, 0x2060, 0x2066, 0x2067, 0x2068, 0x2069, 0xfeff].map(c => String.fromCharCode(c));
        for (const c of unseen) {
            const list = Logic.read(told([{id: "a-12ab", name: "Salon", model: "TV", protocol: "chromecast"}, {id: "b-99cd", name: c + "Sa" + c + "lon" + c, model: "T" + c + "V", protocol: "chromecast"}, {id: "c", name: c + c, model: "Box", protocol: "chromecast"}])).receivers;
            compare(list.map(r => [r.name, r.model, r.mark]).sort(), [["Box", "Box", ""], ["Salon", "TV", "12AB"], ["Salon", "TV", "99CD"]], c.charCodeAt(0).toString(16));
        }
        compare(Logic.read(told([{id: "a", name: "\u200b".repeat(500) + "Salon", model: "", protocol: "chromecast"}])).receivers[0].name, "Salon", "taken out before the length is bounded");
    }

    // What it says is put together in lines, within bounds: a line of 256 K characters, four million characters and 2048 lines a second.
    function test_whatItSaysIsBounded() {
        let h = Logic.take(null, "one\ntw", 1000);
        compare([h.lines, h.rest, h.over], [["one"], "tw", false]);
        h = Logic.take(h, "o\n\nthree\n", 1500);
        compare([h.lines, h.rest, h.over], [["two", "", "three"], "", false]);
        const half = "x".repeat(200000);
        h = Logic.take(null, half, 0);
        verify(!h.over);
        const long = Logic.take(h, half, 5000);
        compare([long.over, long.lines.length, long.rest], [true, 0, ""], "a line that does not end, however slowly it comes");
        verify(Logic.take(null, "x".repeat(262145) + "\n", 0).over);
        verify(!Logic.take(null, "x".repeat(262144) + "\n", 0).over);
        const lines = ("y".repeat(999) + "\n").repeat(200);
        let n = 0;
        for (h = null; n < 50 && !(h !== null && h.over); n++)
            h = Logic.take(h, lines, 100 * n / 10);
        compare([n, h.over], [11, true], "short lines without end");
        h = null;
        for (n = 0; n < 50 && !(h !== null && h.over); n++)
            h = Logic.take(h, lines, 250 * n);
        verify(!h.over, "the same in a time that an engine at work takes");
        verify(Logic.take(null, "\n".repeat(2049), 0).over, "many lines that hold nothing");
        verify(!Logic.take(Logic.take(null, "\n".repeat(2048), 0), "\n".repeat(2048), 1000).over);
    }

    function test_whatIsThere() {
        const said = "grassfield-cast-helper present\ndoubletake offered\n";
        compare([Logic.partOf(said, "grassfield-cast-helper"), Logic.partOf(said, "doubletake"), Logic.partOf(said, "other"), Logic.partOf("", "doubletake"), Logic.partOf("doubletake yes", "doubletake")],
            ["present", "offered", "none", "none", "none"]);
    }

    function test_whatSaysNothing() {
        for (const line of ["", "{", "null", "[]", "7", "{\"event\":\"thumbnail\"}", "{\"event\":7}", "log: starting", undefined, null, " ".repeat(262145)])
            compare(Logic.read(line), null);
        compare(Logic.read(JSON.stringify({event: "state", devices: "x", session: "x"})), {event: "state", receivers: [], session: null});
    }

    function test_theConnection() {
        const phase = s => Logic.read(told([], s)).session;
        for (const [said, is] of [["starting", "starting"], ["authorizing", "starting"], ["pairing", "pairing"], ["casting", "on"], ["converting", "starting"], ["toString", "starting"], [undefined, "starting"]])
            compare(phase({phase: said}).phase, is);
        compare(phase({phase: "pairing", credential: "password"}).credential, "password");
        compare(phase({phase: "pairing", credential: "<b>"}).credential, "pin");
    }

    function test_whyItDidNotWork() {
        const why = o => Logic.read(JSON.stringify(Object.assign({event: "error"}, o)));
        for (const [code, reason] of [["portalDenied", "share"], ["deviceLost", "lost"], ["receiverStopped", "ended"], ["launchRefused", "refused"], ["airplayFailed", "refused"], ["authorizationTimeout", "unanswered"], ["busy", "busy"],
            ["anything", "failed"], ["constructor", "failed"], [undefined, "failed"]])
            compare(why({code: code}).reason, reason);
        compare(why({code: "missingDependency", missing: ["gst-plugin-va", "$(id)", 7, "doubletake"]}), {event: "error", search: false, reason: "missing", missing: ["gst-plugin-va", "doubletake"]});
        // The search's own trouble ends no connection.
        compare(why({code: "avahi"}).search, true);
        compare(why({code: "missingDependency", feature: "discovery", missing: ["avahi"]}).search, true);
        compare(Logic.read("{\"event\":\"warning\",\"code\":\"airplaySound\"}"), {event: "warning", code: "airplaySound"});
        compare(Logic.read("{\"event\":\"warning\",\"code\":\"lateFrames\"}"), {event: "warning", code: ""});
    }

    // Nothing that would let it take the screen again without a click: no token of the portal is asked or given.
    function test_whatItIsAsked() {
        const tv = {id: "cast-1\"},{", name: "TV", model: "", cast: true, airplay: false};
        compare(JSON.parse(Logic.start(tv)), {cmd: "start", device: tv.id, protocol: "chromecast", audio: "tv", width: 1920, height: 1080, fps: 30});
        const other = JSON.parse(Logic.start({id: "a", cast: false, airplay: true}));
        compare([other.protocol, other.airplayPorts], ["airplay", "47840-47849"]);
        const both = JSON.parse(Logic.start({id: "a", cast: true, airplay: true}));
        compare([both.protocol, both.airplayPorts], ["chromecast", undefined], "Google Cast where there is a choice");
        compare(JSON.parse(Logic.discover(true)), {cmd: "discover", on: true});
        compare(JSON.parse(Logic.discover("yes")).on, false);
        compare(JSON.parse(Logic.stop()), {cmd: "stop"});
        compare(JSON.parse(Logic.pair("12\"34")), {cmd: "pair", pin: "12\"34"});
        for (const line of [Logic.start(tv), Logic.pair("1"), Logic.stop(), Logic.discover(true)])
            verify(line.indexOf("\n") < 0);
        verify(Logic.isCode("1234") && Logic.isCode("a b"));
        for (const bad of ["", "  ", "1\n2", "1".repeat(65), 1234, null])
            verify(!Logic.isCode(bad));
    }

    // Always the one name, whatever the network said.
    function test_hyprlandsRequests() {
        compare(Logic.ruleRequest(), "/eval hl.monitor({ output = \"GF-WIRELESS\", mode = \"1920x1080@60\", position = \"auto-right\", scale = 1 })");
        compare(Logic.createRequest(), "/output create headless GF-WIRELESS");
        compare(Logic.removeRequest(), "/output remove GF-WIRELESS");
        verify(Output.is("GF-WIRELESS") && !Output.is("HEADLESS-1") && !Output.is("DP-1") && !Output.is(undefined));
        compare(Output.others(["eDP-1", "GF-WIRELESS", "DP-1"]), ["eDP-1", "DP-1"]);
    }

    function test_whatIsShown() {
        compare(Logic.sourceOf("extend", "eDP-1", ["eDP-1"]), "", "not there yet");
        compare(Logic.sourceOf("extend", "eDP-1", ["eDP-1", "GF-WIRELESS"]), "GF-WIRELESS");
        compare(Logic.sourceOf("mirror", "eDP-1", ["eDP-1", "DP-1"]), "eDP-1");
        compare(Logic.sourceOf("mirror", "DP-9", ["eDP-1"]), "", "never another display than the one looked at");
        compare(Logic.sourceOf("mirror", "", ["eDP-1"]), "");
    }

    // The receiver the keys are on stays chosen while the list changes round it.
    function test_theChosenRowStays() {
        const list = ids => ids.map(id => ({id: id}));
        compare(Logic.rowOf(list(["a", "b", "c"]), "c", 1), 2);
        compare(Logic.rowOf(list(["a", "c"]), "b", 1), 1);
        compare(Logic.rowOf(list(["a"]), "b", 1), 0);
        compare(Logic.rowOf(list(["a", "b"]), "", 0), 0, "the first one, at first");
        compare(Logic.rowOf([], "a", 0), -1);
    }
}
