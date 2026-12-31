import QtQuick
import QtTest

// The keyboard modes of the Dock and of the Plateaus (docs/specs/dock.md, Keyboard; docs/specs/stages.md) hold the keyboard of the
// whole session (a focus grab). Esc was the only way out for someone who was not looking at them (the stability audit of
// 2026-12-30, ST-V05): they also end after a time without a key, at a press anywhere else (KeyboardGrab) and when another surface
// takes the keyboard. The surfaces need Quickshell and a compositor: the lines that count the time run here, read from the
// sources, with a short time; the rest is read as wiring.
TestCase {
    id: test

    name: "KeyboardModes"

    function source(path) {
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl("../../" + path), false);
        xhr.send();
        verify(xhr.responseText.length > 0, path);
        return xhr.responseText;
    }

    readonly property var surfaces: [
        {tag: "Dock", file: "shell/dock/Dock.qml", leave: "root.keyboardMode = false"},
        {tag: "Plateaus", file: "shell/plateaus/Plateaus.qml", leave: "root.leaveKeyboardMode()"}
    ]

    // The surface's own lines: its time without a key, what starts and stops it, what a key does.
    function rig(file) {
        const text = source(file);
        const part = re => {
            const m = re.exec(text);
            verify(m !== null, file + ": " + String(re));
            return m[0];
        };
        const idle = part(/^    readonly property int keyboardIdleMs: (\d+)$/m);
        verify(Number(/(\d+)$/.exec(idle)[1]) >= 30000, "long enough to read a name and choose, with a screen reader too");
        const qml = "import QtQuick\nItem {\nid: root\nproperty bool keyboardMode: false\nfunction interruptDrag() {}\n"
            + "function leaveKeyboardMode(): void { root.keyboardMode = false; }\n"
            + "readonly property int keyboardIdleMs: 150\n"
            + part(/^    onKeyboardModeChanged: \{[^]*?^    \}$/m) + "\n"
            + part(/^    function keyboardUsed\(\): void \{[^]*?^    \}$/m) + "\n"
            + part(/^    Timer \{\s*id: keyboardIdle[^]*?^    \}$/m) + "\n}";
        verify(/id: keyboardIdle\s*interval: root\.keyboardIdleMs\s/.test(qml), "the timer's time is the named one");
        return Qt.createQmlObject(qml, test, "KeyboardModeRig");
    }

    function test_theModeEndsAfterATimeWithoutAKey_data() {
        return test.surfaces;
    }

    function test_theModeEndsAfterATimeWithoutAKey(data) {
        const r = rig(data.file);
        r.keyboardMode = true;
        // Keys keep it: one every 50 ms, for three times the time.
        for (let i = 0; i < 9; i++) {
            wait(50);
            verify(r.keyboardMode, "in use: the mode holds (" + (i + 1) * 50 + " ms)");
            r.keyboardUsed();
        }
        const start = Date.now();
        tryVerify(() => !r.keyboardMode, 1000, "no key: the mode ends by itself");
        verify(Date.now() - start >= 100, "not before its time (" + (Date.now() - start) + " ms)");
        // Left by Esc, then entered again much later: the time counts from the entry, not from before.
        r.keyboardMode = true;
        wait(100);
        r.keyboardMode = false;
        wait(100);
        r.keyboardMode = true;
        wait(100);
        verify(r.keyboardMode, "a new entry has its whole time");
        r.keyboardMode = false;
        r.keyboardUsed();
        wait(250);
        verify(!r.keyboardMode, "a key outside the mode starts nothing");
        r.destroy();
    }

    function test_aPressElsewhereAndAnotherSurfaceEndTheMode_data() {
        return test.surfaces;
    }

    function test_aPressElsewhereAndAnotherSurfaceEndTheMode(data) {
        const text = source(data.file);
        const leave = data.leave.replace(/[.()]/g, "\\$&");
        const holds = data.tag === "Dock" ? "root\\.keyboardMode && win\\.screenName !== \"\" && win\\.screenName === root\\.keyboardScreen" : "win\\.holdsKeyboard";
        verify(new RegExp("KeyboardGrab \\{\\s*windows: \\[win\\]\\s*active: " + holds + "\\s*onCleared: " + leave + "\\s*\\}").test(text),
            "a press anywhere but on the surface ends the mode (the compositor's focus grab, while the surface has the keyboard)");
        // Hyprland drops every grab as a layer turns Exclusive: with the grab above the mode ended as it began (the bench of 2026-12-30).
        verify(/WlrLayershell\.keyboardFocus: [^\n]*\? WlrKeyboardFocus\.OnDemand : WlrKeyboardFocus\.None/.test(text), "the layer is OnDemand while the grab holds the keyboard");
        verify(!/WlrKeyboardFocus\.Exclusive/.test(text), "never Exclusive");
        verify(new RegExp("target: FocusReturn\\s*function onSurfaceOpened\\(name: string\\): void \\{[^}]*" + leave + ";").test(text),
            "another surface takes the keyboard: the mode ends");
        verify(/Keys\.onPressed: root\.keyboardUsed\(\)/.test(text), "a key nothing takes counts as a key");
        if (data.tag === "Dock")
            verify(/onActiveFocusChanged: \{\s*if \(activeFocus\)\s*root\.keyboardUsed\(\);\s*\}/.test(text), "the focus moved to a tile: a key was used");
        else
            verify(/function focusTier\(index: int\): void \{\s*(\/\/[^\n]*\s*)*root\.keyboardUsed\(\);/.test(text), "the focus moved to a tier: a key was used");
    }

    // Under the grab the compositor sends the Dock the pointer wherever it is, and once as the grab starts: only a pointer that
    // moved, on the Dock's own area, ends the mode. The handler's own lines run on a stand-in for the Dock's area.
    function test_onlyAPointerThatMovesOnTheDockEndsTheMode() {
        const m = /property var restedAt: null\s*onPointChanged: \{([^]*?)\n {20}\}/.exec(source("shell/dock/Dock.qml"));
        verify(m !== null, "the Dock's hover handler");
        const body = m[1].replace(/if \(hovered\)\s*PointerTracker\.report\([^\n]*\);/, "");
        verify(body.indexOf("PointerTracker") < 0);
        const r = Qt.createQmlObject("import QtQuick\nItem {\nid: root\nproperty bool keyboardMode: true\nproperty bool hovered: true\n"
            + "property var point: ({position: Qt.point(0, 0)})\nproperty var restedAt: null\n"
            + "Item { id: hitItem; x: 100; y: 200; width: 300; height: 60 }\n"
            + "function at(x, y) { point = {position: Qt.point(x, y)}; moved(); }\nfunction moved() {" + body + "\n}\n}", test, "HoverRig");
        r.at(500, -400);
        r.at(520, 10);
        verify(r.keyboardMode, "the pointer over a window, told to the Dock by the grab");
        r.keyboardMode = false;
        r.at(150, 220);
        r.keyboardMode = true;
        r.at(150, 220);
        r.at(150, 220);
        verify(r.keyboardMode, "a pointer that rests on the Dock as the mode begins");
        r.at(152, 221);
        verify(!r.keyboardMode, "the pointer used on the Dock ends it");
        r.destroy();
    }
}
