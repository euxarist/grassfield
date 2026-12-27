import QtQuick
import QtTest
import Grassfield.Ui

// The header over a sidebar's group (Grassfield.Ui SidebarHeader, docs/design-system.md section 12.9), shared by Files and the Store: small
// capitals drawn by the font, the words read out as they are written, the text where a row's symbol begins, at the foot of its room.
TestCase {
    id: testCase
    name: "SidebarHeader"
    width: 300
    height: 200
    visible: true
    when: windowShown

    Component {
        id: header
        SidebarHeader {
            width: 200
            text: "On This Computer"
        }
    }

    function test_theHeader() {
        const h = createTemporaryObject(header, testCase);
        const words = h.children[0];
        compare(words.text, "On This Computer", "the words as they are written");
        compare(words.Accessible.name, "On This Computer", "and as they are read out");
        compare(words.Accessible.role, Accessible.Heading);
        compare(words.font.capitalization, Font.AllUppercase, "the capitals are the drawing's");
        compare(words.font.pixelSize, Tokens.typographyCaptionSize);
        compare(words.font.weight, Tokens.typographyTitleWeight);
        fuzzyCompare(words.font.letterSpacing, Tokens.typographyCaptionSize * Tokens.sidebarHeaderTracking, 0.01);
        verify(Qt.colorEqual(words.color, Appearance.windowSecondary));
        compare(words.x, Tokens.spacingSm);
    }

    // The host gives it the room over its group: the words stand at its foot, near their rows, and a long word is elided.
    function test_itsRoom() {
        const h = createTemporaryObject(header, testCase, {height: 34});
        const words = h.children[0];
        compare(words.y + words.height, 34 - Tokens.spacingXs);
        h.text = "A group with a name much longer than any sidebar is wide";
        verify(words.truncated);
        verify(words.x + words.width <= h.width - Tokens.spacingSm);
    }
}
