import QtQuick
import QtTest
import Grassfield.Ui

// A change of appearance is one frame for every control (UI audit of 2026-12-12, M1): while Appearance.dark and the appearance
// the interface settled on differ (`switching`, motion.fast), the controls' colour behaviours stand down. `switching` is told
// before the colours, so a behaviour guarded by it never starts a fade from the old colour.
TestCase {
    id: tc

    name: "AppearanceSwitch"
    width: 200
    height: 100
    visible: true
    when: windowShown

    Rectangle {
        id: swatch
        width: 40
        height: 40
        color: Appearance.colors.windowBackground

        Behavior on color {
            enabled: !Appearance.switching
            ColorAnimation {
                duration: Tokens.motionSlow
            }
        }
    }

    Switch {
        id: control
        checked: false
    }

    function init() {
        Appearance.dark = true;
        Appearance.settledDark = true;
    }

    function cleanup() {
        Appearance.dark = true;
        Appearance.settledDark = true;
    }

    function test_theColourChangesInTheSameFrame() {
        verify(!Appearance.switching);
        Appearance.dark = false;
        verify(Appearance.switching, "switching while the appearance changes");
        verify(Qt.colorEqual(swatch.color, Appearance.colors.windowBackground), "the new colour at once, not a fade from the old one");
    }

    function test_itSettlesAfterMotionFast() {
        Appearance.dark = false;
        tryCompare(Appearance, "switching", false, Tokens.motionFast + 1000);
        compare(Appearance.settledDark, false);
    }

    // Outside a change of appearance the behaviours run (a hover or a check still fades).
    function test_behavioursRunOtherwise() {
        verify(!Appearance.switching);
        const before = swatch.color;
        swatch.color = "#123456";
        verify(!Qt.colorEqual(swatch.color, "#123456"), "a fade outside an appearance change");
        swatch.color = Qt.binding(() => Appearance.colors.windowBackground);
        tryVerify(() => Qt.colorEqual(swatch.color, Appearance.colors.windowBackground), Tokens.motionSlow + 1000);
        void before;
    }
}
