import QtQuick
import QtTest
import Grassfield.Ui

// The menu bar's forms (shell/menubar/BarButton.qml, MenuBar.qml, the bar's glyphs; docs/specs/menubar.md 6-glyphs and 6-plate;
// the UI audit of 2026-12-09, 5.1): the open item's plate is the menus' highlight shape at one margin for every item; every
// status glyph is drawn at the one size; the Wi-Fi is stroked, not filled bands; Quick Settings' glyph is not a pair of switches.
// BarButton needs the shell's services, so its source is read (as tst_visualaudit does for the bar).
TestCase {
    name: "MenuBarForms"

    function read(path) {
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl(path), false);
        xhr.send();
        return xhr.responseText;
    }

    function test_theOpenItemsPlate() {
        const src = read("../../shell/menubar/BarButton.qml");
        verify(src.length > 0);
        verify(/objectName: "barHighlight"/.test(src));
        verify(/radius: Tokens\.radiusHighlight/.test(src), "the menus' highlight radius");
        verify(!/radius: height \/ 2/.test(src), "no capsule");
        verify(/x: contentBox\.x - Tokens\.menubarHighlightPad/.test(src) && /width: contentBox\.width \+ 2 \* Tokens\.menubarHighlightPad/.test(src),
            "one margin beyond the content");
        verify(!/highlightOutset/.test(src + read("../../shell/menubar/MenuBar.qml")), "no margin per item");
        compare(Tokens.menubarHighlightPad, Tokens.spacingSm);
        compare(Tokens.radiusMenu - Tokens.menuPadding, 7);
    }

    function test_oneSizeForTheStatusGlyphs() {
        const bar = read("../../shell/menubar/MenuBar.qml");
        verify(!/IconScale/.test(bar));
        const tokens = read("../../ui/tokens/tokens.json");
        verify(tokens.length > 0);
        verify(!/"wifiIconScale"|"volumeIconScale"/.test(tokens), "the scale tokens are retired");
    }

    // Grassfield Glyphs (ADR-0114; tests/ci/icon_glyphs.py checks every file): a weak signal keeps Wi-Fi's whole shape, the
    // missing arcs faint; a full one has none.
    function test_wifiKeepsItsShape() {
        for (const dir of ["../../branding/icons/symbolic/", "../../ui/Grassfield/Ui/icons-bar/"]) {
            for (const size of ["", "20/", "16/"]) {
                for (const n of ["wifi-1", "wifi-2"])
                    verify(/fill-opacity="0\.3"/.test(read(dir + size + n + ".svg")), dir + size + n);
                verify(read(dir + size + "wifi-3.svg").length > 0);
                verify(!/fill-opacity/.test(read(dir + size + "wifi-3.svg")), dir + size + "wifi-3");
            }
        }
    }

}
