import QtQuick
import QtTest
import Grassfield.Ui

// The clock role (cahier des charges R-5.3.2, R-5.3.4, R-5.3.5; docs/design-system.md section 5; ADR-0068, ADR-0121): ClockText is
// set in Grassfield Sans at typography.clockSize and typography.clockWeight, the optical size following the size, follows Text Size and
// never density, and takes the face's tabular digits: a time never moves sideways as its digits change. It is palette-free (the
// colour is the host's, the lock screen's dark palette whatever the appearance) and its text is ignored by assistive technologies
// (the host names the clock).
TestCase {
    id: testCase
    name: "ClockText"
    width: 800
    height: 300
    visible: true
    when: windowShown

    Component {
        id: clockComponent
        ClockText {
            color: Tokens.colorDark.text
        }
    }

    function cleanup() {
        Appearance.textScale = 1;
        Appearance.density = "comfort";
        Appearance.dark = false;
    }

    function make(text) {
        const c = createTemporaryObject(clockComponent, testCase, {text: text});
        verify(c !== null);
        return c;
    }

    // The time as drawn.
    function drawn(c) {
        const text = Array.from(c.children).find(it => it.textFormat !== undefined);
        verify(text !== undefined);
        return text;
    }

    function test_theFaceAtTheClockRole() {
        const c = make("9:41");
        compare(c.pixelSize, Tokens.typographyClockSize);
        compare(Tokens.typographyClockSize, 96);
        compare(Tokens.typographyClockWeight, 400);
        const t = drawn(c);
        compare(t.text, "9:41");
        compare(t.font.family, "Grassfield Sans");
        compare(t.fontInfo.family, "Grassfield Sans");
        compare(t.font.pixelSize, Tokens.typographyClockSize);
        compare(t.font.weight, Tokens.typographyClockWeight);
        compare(t.font.variableAxes["opsz"], Tokens.typographyOpticalMax, "the optical size follows the size, up to the axis's top");
        verify(t.Accessible.ignored, "the host names the clock");
    }

    // R-5.3.4: the digits are tabular, whatever they are.
    function test_theTimeNeverMovesSideways() {
        const wide = make("00:00").implicitWidth;
        verify(wide > 0);
        // The width told and the width drawn, which two objects set (the text's own digits could be left proportional).
        for (const time of ["00:00", "11:11", "12:34", "09:47", "20:58", "23:59"]) {
            const c = make(time);
            fuzzyCompare(c.implicitWidth, wide, 0.01, time);
            fuzzyCompare(drawn(c).implicitWidth, wide, 2, time + ", as drawn"); // the ink of a last digit may pass its advance
        }
        // An hour that gains a digit is one digit wider, no more.
        fuzzyCompare(make("10:00").implicitWidth - make("9:59").implicitWidth, make("88").implicitWidth - make("8").implicitWidth, 0.01);
    }

    // Text Size scales the clock (typography.clockSize is marked textScale); density never does.
    function test_textSizeScalesItDensityNever() {
        const c = make("9:41");
        const before = c.implicitWidth;
        Appearance.density = "dense";
        compare(c.pixelSize, 96, "density leaves the clock alone");
        compare(c.implicitWidth, before);
        Appearance.textScale = 1.3;
        compare(c.pixelSize, Math.round(96 * 1.3), "Text Size scales it");
        tryVerify(() => c.implicitWidth > before, 1000, "wider: " + c.implicitWidth);
        compare(drawn(c).font.pixelSize, Math.round(96 * 1.3));
    }

    // The clock widget of the Feed (R-5.3.2): a smaller size, shrunk to a width when the time does not fit, never under the body
    // size; it keeps the shapes of the size asked for.
    function test_aSmallerSizeFitsAWidth() {
        const c = createTemporaryObject(clockComponent, testCase, {text: "12:45", pixelSize: Tokens.widgetBigSize});
        verify(c !== null);
        compare(c.drawnSize, Tokens.widgetBigSize, "no width asked: the size asked");
        const natural = c.implicitWidth;
        c.fitWidth = Math.round(natural * 0.6);
        verify(c.drawnSize < Tokens.widgetBigSize, "shrunk: " + c.drawnSize);
        tryVerify(() => c.implicitWidth <= c.fitWidth + 1, 1000, c.implicitWidth + " in " + c.fitWidth);
        compare(drawn(c).font.pixelSize, c.drawnSize);
        compare(drawn(c).font.variableAxes["opsz"], Appearance.axes(Tokens.widgetBigSize)["opsz"], "the shapes of the size asked for");
        c.fitWidth = 1;
        compare(c.drawnSize, Tokens.typographyBodySize, "never under the body size");
        c.fitWidth = natural * 2;
        compare(c.drawnSize, Tokens.widgetBigSize, "room enough: the size asked");
    }

    // Palette-free: the host's colour, whatever the appearance.
    function test_theHostsColourWhateverTheAppearance() {
        const c = make("12:05");
        for (const dark of [false, true]) {
            Appearance.dark = dark;
            const color = drawn(c).color;
            verify(Qt.colorEqual(color, Tokens.colorDark.text), (dark ? "dark: " : "light: ") + color);
        }
        const src = (() => {
                const xhr = new XMLHttpRequest();
                xhr.open("GET", Qt.resolvedUrl("../../ui/Grassfield/Ui/ClockText.qml"), false);
                xhr.send();
                return xhr.responseText;
            })();
        verify(src.length > 0);
        verify(!/\bAppearance\b/.test(src.replace(/\/\/[^\n]*/g, "")), "ClockText reads nothing of the appearance");
    }
}
