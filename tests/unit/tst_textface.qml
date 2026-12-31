import QtQuick
import QtTest
import Grassfield.Ui

// The text face (cahier des charges R-5.3.1; docs/design-system.md section 5; ADR-0113): Grassfield Sans is the font drawn, each weight
// of it, and a text's optical size follows its size.
TestCase {
    id: testCase
    name: "TextFace"
    width: 900
    height: 300
    visible: true
    when: windowShown

    Component {
        id: textComponent
        Text {
            property int size: 13
            text: "Quel temps fait-il à Yaoundé ?"
            textFormat: Text.PlainText
            font.family: Appearance.fontFamily
            font.pixelSize: size
            font.variableAxes: Appearance.axes(size)
        }
    }

    function test_theFaceIsThere() {
        compare(TextFace.family, "Grassfield Sans");
        compare(TextFace.family, Tokens.typographyFamily);
        compare(Appearance.fontFamily, TextFace.family);
        const text = createTemporaryObject(textComponent, testCase);
        compare(text.fontInfo.family, "Grassfield Sans", "and it is the font drawn, not a fallback");
    }

    function test_theOpticalSizeFollowsTheSize() {
        compare(Appearance.axes(13)["opsz"], 13);
        compare(Appearance.axes(26)["opsz"], 26);
        compare(Object.keys(Appearance.axes(26)).length, 1, "the weight stays the font's own");
        // Clamped to the font's range.
        compare(Appearance.axes(4)["opsz"], Tokens.typographyOpticalMin);
        compare(Appearance.axes(400)["opsz"], Tokens.typographyOpticalMax);
    }

    // What the axis is for: beside its own size, small text is set looser and large text tighter.
    function test_smallTextIsLooserLargeTextTighter() {
        const perPixel = size => {
            const text = createTemporaryObject(textComponent, testCase, {size: size});
            return text.implicitWidth / size;
        };
        const small = perPixel(11);
        const body = perPixel(15);
        const large = perPixel(44);
        verify(small > body && body > large, small + ", " + body + ", " + large);
    }

    // The two files of a style (ADR-0113): each weight of the interface is drawn by its own shapes, so a heavier one is wider.
    function test_theWeightsAreDrawn() {
        let last = 0;
        for (const weight of [400, 500, 600, 700]) {
            const text = createTemporaryObject(textComponent, testCase, {size: 34});
            text.font.weight = weight;
            verify(text.implicitWidth > last, weight + ": " + text.implicitWidth + " after " + last);
            last = text.implicitWidth;
        }
    }

    // Two flat signs in a row stay two signs: the password prompt shows the command it is asked for, and "--force" must not read as a
    // dash (the security review of 2026-12-31). The font opens the pair by its kerning, which is what is measured here.
    function test_twoFlatSignsStayTwo() {
        for (const [weight, italic] of [[400, false], [600, false], [700, false], [400, true]])
            for (const size of [11, 13, 26])
                for (const pair of ["--", "-–", "–-", "==", "=-", "++"]) {
                    const text = createTemporaryObject(textComponent, testCase, {size: size, text: pair.repeat(10)});
                    text.font.weight = weight;
                    text.font.italic = italic;
                    const kerned = text.implicitWidth;
                    text.font.features = {"kern": 0};
                    const apart = (kerned - text.implicitWidth) / 19;
                    verify(apart >= 0.06 * size, `${pair} at ${size}, weight ${weight}${italic ? ", italic" : ""}: opened by ${apart} px`);
                }
    }
}
