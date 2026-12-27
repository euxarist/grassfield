import QtQuick
import QtTest
import "../../shell/agent/Tools.js" as Tools
import "../../shell/search/Steps.js" as Steps

// Tools.js (ADR-0094 D-4, docs/specs/act.md): what an agent may ask for, and the step of the closed list each call stands for.
TestCase {
    name: "AgentTools"

    readonly property string handle: "w0123abcd"

    // One valid call of each tool, for every value of its argument.
    function calls(name) {
        const wanted = Tools.find(name).args;
        const keys = Object.keys(wanted).filter(k => wanted[k] !== "handle");
        const base = wanted.window === "handle" ? {window: handle} : {};
        return keys.length === 0 ? [base] : wanted[keys[0]].map(v => Object.assign({[keys[0]]: v}, base));
    }

    function test_everyCallIsAStepOfTheList() {
        for (const name of Object.keys(Tools.TOOLS).filter(n => n !== "read_desktop" && n !== "list_windows")) {
            const tool = Tools.find(name);
            verify(tool.asks, name + " asks the person");
            for (const args of calls(name)) {
                verify(Tools.valid(name, args), name + " " + JSON.stringify(args));
                const step = Tools.step(name, args, "a1b2", 50);
                verify(Steps.valid(step), name + " " + JSON.stringify(step));
                compare(step.window, tool.window ? "a1b2" : undefined);
            }
        }
        compare(Tools.step("read_desktop", {}, "", 0), null);
        compare(Tools.step("list_windows", {}, "", 0), null);
    }

    function test_whatIsNotThere() {
        for (const name of ["open", "settings", "lock", "toString", "__proto__", "", undefined])
            compare(Tools.find(name), null, String(name));
        // Neither an app nor a page opens, and nothing else of the list of Search but these.
        const actions = Object.keys(Tools.TOOLS).map(n => Tools.step(n, calls(n)[0], "a1", 50)).filter(s => s !== null).map(s => s.action).sort();
        compare(actions, ["appearance", "arrange", "calm", "media", "minimize", "mute", "nightlight", "place", "volume"]);
    }

    function test_values() {
        for (const [name, args] of [["set_calm", {}], ["set_calm", {calm: "forever"}], ["set_calm", {calm: "on", also: 1}], ["set_calm", {calm: ["on"]}], ["set_muted", {muted: "on"}], ["set_muted", {muted: 1}],
                ["set_appearance", {appearance: ""}], ["read_desktop", {a: 1}], ["place_window", {place: "left"}], ["place_window", {window: "a1b2", place: "left"}],
                ["place_window", {window: 1, place: "left"}], ["place_window", {window: handle + "\n", place: "left"}], ["minimize_window", {window: "__proto__"}], ["step_volume", {direction: "up", by: 90}]])
            verify(!Tools.valid(name, args), name + " " + JSON.stringify(args));
        verify(Tools.valid("read_desktop", {}));
    }

    function test_volumeByOneStep() {
        const to = (direction, now) => Tools.step("step_volume", {direction: direction}, "", now).value;
        compare([to("up", 50), to("down", 50), to("up", 98), to("down", 3), to("up", 100), to("down", 0)], [55, 45, 100, 0, 100, 0]);
    }

    function test_handles() {
        const win = (address, app) => ({address: address, app: app});
        const draw = list => () => list.shift();
        const first = Tools.handles({}, [win("a1", "paper"), win("b2", "mail")], draw([0.5, 0.5, 0.25]));
        compare(first, {w80000000: win("a1", "paper"), w40000000: win("b2", "mail")}, "never the same handle twice");
        const next = Tools.handles(first, [win("b2", "mail"), win("c3", "paper")], draw([0.5, 0]));
        compare(next, {w40000000: win("b2", "mail"), w00000000: win("c3", "paper")}, "a window keeps its handle; a closed one's is dropped, and not given to the next");
        const reused = Tools.handles(next, [win("b2", "paper"), win("c3", "paper")], draw([0.25, 0.75]));
        compare(reused, {wc0000000: win("b2", "paper"), w00000000: win("c3", "paper")}, "the address of a closed window, another app's now, is another window");
        const top = {};
        const one = Tools.handles({}, [Object.assign(win("a1", "paper"), {top: top})], () => 0);
        compare(Object.keys(Tools.handles(one, [Object.assign(win("a1", "paper"), {top: top})], () => 0.5)), ["w00000000"], "the same window");
        compare(Object.keys(Tools.handles(one, [Object.assign(win("a1", "paper"), {top: {}})], () => 0.5)), ["w80000000"], "another one, of the same app at the same address");
        compare(Tools.handles(next, [], () => 0), {});
        compare(Object.keys(first).length, 2);
        for (const h of Object.keys(next))
            verify(Tools.valid("minimize_window", {window: h}), h);
    }

    function test_refusedLongerEachTime() {
        compare([1, 2, 3, 4, 5, 6, 100].map(n => Tools.refusedMs(n) / 1000), [30, 60, 120, 240, 480, 480, 480]);
    }
}
