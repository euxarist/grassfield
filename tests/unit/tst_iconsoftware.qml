pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import Grassfield.Ui

// A symbol is drawn whatever the renderer (GF-RQ-006): Qt Quick's software renderer, which the offscreen tests use and a machine without
// a usable graphics driver falls back to, runs no shader and says nothing of it, so every symbol of the interface was missing there. The
// pixels are read: the glyph is there, in its colour, at its size, and follows a change.
TestCase {
    id: tc
    name: "IconSoftware"
    width: 200
    height: 200
    visible: true
    when: windowShown

    Component {
        id: board
        Rectangle {
            property alias icon: glyph
            width: 48
            height: 48
            color: "#FFFFFF"
            Icon {
                id: glyph
                anchors.centerIn: parent
                name: "search"
                size: 24
                color: "#C00000"
                followsText: false
            }
        }
    }

    // The ink of `item`: how many pixels are of `ink` (a stroke's middle), how many are neither it nor the ground, and the box they fill.
    function drawn(item, ink) {
        const image = tc.grabImage(item);
        const found = {ink: 0, other: 0, left: image.width, right: -1, top: image.height, bottom: -1};
        for (let y = 0; y < image.height; y++) {
            for (let x = 0; x < image.width; x++) {
                const p = image.pixel(x, y);
                if (p.r > 0.99 && p.g > 0.99 && p.b > 0.99)
                    continue;
                if (Math.abs(p.r - ink.r) < 0.02 && Math.abs(p.g - ink.g) < 0.02 && Math.abs(p.b - ink.b) < 0.02)
                    found.ink++;
                else
                    found.other++;
                found.left = Math.min(found.left, x);
                found.right = Math.max(found.right, x);
                found.top = Math.min(found.top, y);
                found.bottom = Math.max(found.bottom, y);
            }
        }
        return found;
    }

    function test_aSymbolIsDrawnInItsColour() {
        const b = createTemporaryObject(board, tc);
        tryVerify(() => tc.drawn(b, Qt.color("#C00000")).ink > 20, 2000, "the glyph is drawn in its colour");
        const g = tc.drawn(b, Qt.color("#C00000"));
        verify(g.left >= 12 && g.right < 36 && g.top >= 12 && g.bottom < 36, "inside its box " + JSON.stringify(g));
        verify(g.right - g.left >= 14, "at its size " + JSON.stringify(g));
        b.icon.color = "#0040C0";
        tryVerify(() => tc.drawn(b, Qt.color("#0040C0")).ink > 20, 2000, "it follows its colour");
        compare(tc.drawn(b, Qt.color("#C00000")).ink, 0);
        b.icon.name = "";
        tryVerify(() => {
            const none = tc.drawn(b, Qt.color("#0040C0"));
            return none.ink + none.other === 0;
        }, 2000, "no name, nothing drawn");
    }

    // The colour's alpha is the glyph's opacity, once: not in the picture and on the item both.
    function test_aFaintColourIsFaintOnce() {
        const b = createTemporaryObject(board, tc);
        b.icon.color = Qt.rgba(0, 0, 0, 0.5);
        tryVerify(() => tc.drawn(b, Qt.color("#808080")).ink > 20, 2000, "half black over white is mid grey");
    }

    // The mark's hills: only its line was drawn. An app's icon in a mode that a shader draws: none was.
    Component {
        id: pictures
        Rectangle {
            property alias mark: mark
            property alias appIcon: appIcon
            width: 48
            height: 100
            color: "#FFFFFF"
            GrassfieldMark {
                id: mark
                x: 8
                y: 8
                size: 32
                color: "#1F6038"
            }
            TintedIcon {
                id: appIcon
                y: 50
                size: 48
                mode: "dark"
                asynchronous: false
                source: Qt.resolvedUrl("../fixtures/icons/blue-plate-white-glyph.svg")
            }
        }
    }

    function test_theMarkAndTheIconsOfAModeAreDrawn() {
        const b = createTemporaryObject(pictures, tc);
        const ink = item => {
            const image = tc.grabImage(item);
            let n = 0;
            for (let y = 0; y < image.height; y++)
                for (let x = 0; x < image.width; x++) {
                    const p = image.pixel(x, y);
                    if (p.a > 0.9 && p.r + p.g + p.b < 2.7)
                        n++;
                }
            return n;
        };
        const line = b.mark.lineItem;
        tryVerify(() => ink(b.mark) > 2 * line.width * line.height, 2000, "the hills, not the line alone");
        tryVerify(() => ink(b.appIcon) > 200, 2000, "the app's icon");
    }

    // The stand-in is the software renderer's alone: with a graphics driver it is never loaded, nor is Qt's module for it.
    function test_theStandInIsForTheSoftwareRendererAlone() {
        const b = createTemporaryObject(pictures, tc);
        const software = b.GraphicsInfo.api === GraphicsInfo.Software;
        const count = item => {
            let n = String(item).indexOf("IconSoftware") === 0 ? 1 : 0;
            for (const c of item.children)
                n += count(c);
            return n;
        };
        const i = createTemporaryObject(board, tc);
        waitForRendering(tc);
        compare(count(b.mark), software ? 1 : 0, "the mark");
        compare(count(i.icon), software ? 1 : 0, "a symbol");
        compare(b.appIcon.effectFailed, software, "an app's icon keeps its mode where a shader runs");
    }

    // What shows a symbol in a control: a check mark.
    Component {
        id: checkBox
        CheckBox {
            text: ""
            checked: true
        }
    }

    // Inside the box, the pixels at least 40 % of the way from its fill to the mark's colour (its strokes are 1.5 px, in slope).
    function test_aCheckedBoxShowsItsMark() {
        const box = createTemporaryObject(checkBox, tc);
        verify(box !== null);
        const inside = () => {
            const mark = Qt.color(box.accentFill ? Appearance.colors.selectionText : Appearance.colors.text);
            const image = tc.grabImage(box);
            const middle = Math.round(image.height / 2);
            const fill = image.pixel(2, middle);
            let n = 0;
            for (let y = middle - 5; y <= middle + 5; y++)
                for (let x = 2; x < Tokens.controlCheckBoxSize - 2; x++)
                    if ((image.pixel(x, y).r - fill.r) / (mark.r - fill.r) > 0.4)
                        n++;
            return n;
        };
        tryVerify(() => inside() > 5, 2000, "the check mark's pixels are there");
    }
}
