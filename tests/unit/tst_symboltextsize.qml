import QtQuick
import QtTest
import Grassfield.Ui

// Symbols follow Text Size with the text they accompany (docs/design-system.md section 10; finish plan J3): an Icon at an
// optical size (16, 20, 24) is drawn at that size times Appearance.textScale, on whole device pixels; fixed chrome
// (`followsText: false`, the menu bar's bold glyphs) and pictures larger than control.textSymbolMax keep their size.
// Run at QT_SCALE_FACTOR 1, 1.25 and 2 for the pixel grid.
TestCase {
    id: tc
    name: "SymbolTextSize"
    width: 300
    height: 120
    visible: true
    when: windowShown

    Row {
        Icon {
            id: menuSymbol
            name: "gear"
            size: Tokens.menuIconSize
        }
        Icon {
            id: rowSymbol
            name: "gear"
            size: Tokens.controlToolIconSize
        }
        Icon {
            id: chrome
            name: "gear"
            size: Tokens.controlToolIconSize
            followsText: false
        }
        Icon {
            id: bar
            name: "wifi-3"
            heavy: true
            size: Tokens.menubarIconSize
        }
        Icon {
            id: picture
            name: "lock"
            size: Tokens.panelAlertIconGlyph
        }
        ToolButton {
            id: tool
            iconName: "gear"
            accessibleName: "Tool"
        }
        CheckBox {
            id: check
            checked: true
            accessibleName: "Check"
        }
    }

    function cleanup() {
        Appearance.textScale = 1;
    }

    function find(root, test) {
        const stack = [root];
        while (stack.length > 0) {
            const it = stack.shift();
            if (test(it))
                return it;
            for (let i = 0; i < it.children.length; i++)
                stack.push(it.children[i]);
        }
        return null;
    }

    function onDeviceGrid(icon) {
        const r = icon.pixelRatio;
        verify(PixelGrid.onGrid(icon.width, r), icon.name + " " + icon.width + " is whole device pixels at " + r);
        compare(icon.devicePixels, Math.round(icon.scaledSize * r), "decoded at its drawn size");
    }

    function test_atOneNothingMoves() {
        compare(menuSymbol.scaledSize, Tokens.menuIconSize);
        compare(rowSymbol.scaledSize, Tokens.controlToolIconSize);
        compare(Appearance.symbolSize(Tokens.menuIconSize), Tokens.menuIconSize);
    }

    function test_symbolsWithTextGrowWithIt_data() {
        return [{tag: "1.1", scale: 1.1}, {tag: "1.2", scale: 1.2}, {tag: "1.3", scale: 1.3}];
    }

    function test_symbolsWithTextGrowWithIt(data) {
        Appearance.textScale = data.scale;
        fuzzyCompare(menuSymbol.scaledSize, Tokens.menuIconSize * data.scale, 1e-6);
        fuzzyCompare(rowSymbol.scaledSize, Tokens.controlToolIconSize * data.scale, 1e-6);
        fuzzyCompare(Appearance.symbolSize(Tokens.menuIconSize), Tokens.menuIconSize * data.scale, 1e-6);
        // Drawn on whole device pixels, never more than half a device pixel from the scaled size.
        for (const icon of [menuSymbol, rowSymbol]) {
            onDeviceGrid(icon);
            verify(Math.abs(icon.width - icon.scaledSize) <= 0.5 / icon.pixelRatio + 1e-6, icon.name + " near its scaled size");
            verify(icon.width > icon.size, "it grew");
        }
    }

    function test_fixedChromeAndPicturesKeepTheirSize() {
        Appearance.textScale = 1.3;
        compare(chrome.scaledSize, Tokens.controlToolIconSize, "followsText false");
        verify(!bar.followsText, "the menu bar's bold glyphs are fixed by default");
        compare(bar.scaledSize, Tokens.menubarIconSize);
        verify(Tokens.panelAlertIconGlyph > Tokens.controlTextSymbolMax);
        compare(picture.scaledSize, Tokens.panelAlertIconGlyph, "a picture larger than the largest optical size");
        compare(Appearance.symbolSize(Tokens.panelAlertIconGlyph), Tokens.panelAlertIconGlyph);
        const toolGlyph = find(tool.contentItem, i => i.name === "gear");
        verify(toolGlyph !== null);
        compare(toolGlyph.scaledSize, Tokens.controlToolIconSize, "a tool button's box does not follow Text Size");
        const mark = find(check, i => i.name === "checkmark");
        verify(mark !== null);
        verify(!mark.followsText, "a check box's mark stays inside its box");
        onDeviceGrid(chrome);
    }
}
