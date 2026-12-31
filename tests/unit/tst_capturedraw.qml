import QtQuick
import QtTest
import "../../shell/capture"
import "../../shell/capture/CaptureDraw.js" as Draw

// Draw on Screen's decisions and its bar (ADR-0079 section 5; docs/specs/capture-suite.md § 3.5): the tools' letters, where the
// displays lie in the one drawing, what the helper's state means while the screen is being frozen, and the bar's buttons. The
// drawing itself is tests/unit/drawing, the surface tests/shell/draw_screen.sh.
TestCase {
    id: test

    name: "CaptureDraw"
    width: 1000
    height: 200
    visible: true
    when: windowShown

    Component {
        id: barComponent

        DrawBar {
            property var asked: []

            onClosed: asked = asked.concat(["close"])
            onToolChosen: name => asked = asked.concat(["tool:" + name])
            onSwatchChosen: name => asked = asked.concat(["swatch:" + name])
            onUndone: asked = asked.concat(["undo"])
            onFreezeToggled: asked = asked.concat(["freeze"])
        }
    }

    function test_everyToolHasItsLetter() {
        compare(Draw.TOOLS.map(tool => Draw.toolFor(Qt["Key_" + Draw.KEYS[tool]])), Draw.TOOLS);
        compare(Draw.toolFor(Qt.Key_T), "", "a tool of the editor that is not here");
        compare(Draw.toolFor(Qt.Key_Escape), "");
    }

    function test_origin() {
        compare(Draw.origin([]), {x: 0, y: 0});
        compare(Draw.origin([{x: 0, y: 0}]), {x: 0, y: 0});
        compare(Draw.origin([{x: 0, y: 200}, {x: -1920, y: 0}, {x: 1536, y: 300}]), {x: -1920, y: 0}, "a display on the left has a negative place");
    }

    function test_freezeStep() {
        const frozen = {phase: "frozen", kind: "tool", token: "ab".repeat(16), frames: [{output: "DP-1"}]};
        compare(Draw.freezeStep(frozen, true), "show");
        compare(Draw.freezeStep(Object.assign({}, frozen, {frames: []}), true), "stop", "pictures that do not read");
        compare(Draw.freezeStep(Object.assign({}, frozen, {kind: "shot"}), true), "stop", "a screenshot's: not its own");
        compare(Draw.freezeStep({phase: "idle"}, false), "wait", "the helper has not taken the request yet");
        compare(Draw.freezeStep({phase: "shooting"}, false), "wait");
        compare(Draw.freezeStep({phase: "idle"}, true), "stop", "it finished without pictures");
    }

    function test_theBar() {
        const bar = createTemporaryObject(barComponent, test, {tool: "arrow", swatch: "green"});
        const button = name => findChild(bar, name);
        for (const tool of Draw.TOOLS) {
            compare(button("tool_" + tool).checked, tool === "arrow", tool);
            verify(button("tool_" + tool).accessibleName !== "" && button("tool_" + tool).tooltip.indexOf("(" + Draw.KEYS[tool] + ")") > 0, tool);
        }
        for (const tool of Draw.TOOLS)
            mouseClick(button("tool_" + tool));
        compare(bar.asked, Draw.TOOLS.map(tool => "tool:" + tool));
        bar.asked = [];
        verify(!button("undo").enabled, "nothing to take back");
        bar.canUndo = true;
        for (const name of ["undo", "freeze", "swatch_blue", "close"])
            mouseClick(button(name));
        compare(bar.asked, ["undo", "freeze", "swatch:blue", "close"]);
    }

    function source(path) {
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl("../../" + path), false);
        xhr.send();
        verify(xhr.responseText.length > 0, path);
        return xhr.responseText;
    }

    // The bar is off the screen while the helper takes its picture ("shooting"). A helper that ended without saying so left that
    // state behind, and the bar stayed hidden for good: a surface over every display that holds the pointer and the keyboard, with
    // Esc as the only way out (the stability audit of 2026-12-30, ST-V06). CaptureDraw.qml's own lines run here with a short wait
    // (the surface needs Quickshell): past it the bar and the drawing are back, and the next state starts afresh.
    function test_aShotThatNeverEndsBringsTheBarBack() {
        const draw = source("shell/capture/CaptureDraw.qml");
        const part = re => {
            const m = re.exec(draw);
            verify(m !== null, String(re));
            return m[0].replace(/CaptureState\./g, "capture.");
        };
        const timer = part(/^    Timer \{\s*id: shotPatience[^]*?^    \}$/m);
        verify(/interval: Tokens\.captureFreezeWaitMs/.test(timer), "the longest a picture takes, already a token");
        verify(/running: root\.open && CaptureState\.phase === "shooting"/.test(draw));
        const text = "import QtQuick\nItem {\nid: root\nproperty bool open: false\nproperty bool freezing: false\nproperty alias capture: capture\n"
            + "QtObject { id: capture; property string phase: 'idle' }\n"
            + part(/^    property bool shotOverdue: false$/m) + "\n" + part(/^    readonly property bool shooting: .*$/m) + "\n"
            + part(/^    readonly property bool barShown: .*$/m) + "\n" + part(/^    readonly property bool sceneShown: .*$/m) + "\n"
            + timer.replace("interval: Tokens.captureFreezeWaitMs", "interval: 150") + "\n"
            + "Connections {\ntarget: capture\n" + part(/^        function onPhaseChanged\(\): void \{[^]*?^        \}$/m) + "\n}\n}";
        const rig = Qt.createQmlObject(text, test, "DrawShotPatience");
        rig.open = true;
        verify(rig.barShown && rig.sceneShown);
        rig.capture.phase = "shooting";
        verify(!rig.barShown, "a picture is being taken: the bar is off the screen");
        verify(rig.sceneShown, "the drawing is in the picture");
        rig.capture.phase = "idle";
        verify(rig.barShown, "the picture is taken");
        // The screen is being frozen under the drawing, and the helper stops there.
        rig.freezing = true;
        rig.capture.phase = "shooting";
        verify(!rig.barShown && !rig.sceneShown);
        wait(80);
        verify(!rig.barShown, "still within the time a picture takes");
        tryVerify(() => rig.barShown && rig.sceneShown, 1000, "the bar and the drawing are back by themselves");
        rig.capture.phase = "idle";
        verify(rig.barShown && !rig.shotOverdue);
        rig.capture.phase = "shooting";
        verify(!rig.barShown, "the next picture hides the bar again");
        rig.open = false;
        wait(250);
        verify(!rig.shotOverdue, "nothing is counted while it is closed");
        rig.destroy();
    }

    // The helper is busy (a recording): the screen cannot be frozen, but a frozen one can be let go.
    function test_freezeNeedsTheHelper() {
        const bar = createTemporaryObject(barComponent, test, {canFreeze: false});
        const freeze = findChild(bar, "freeze");
        verify(!freeze.enabled);
        bar.frozen = true;
        verify(freeze.enabled && freeze.checked);
    }
}
