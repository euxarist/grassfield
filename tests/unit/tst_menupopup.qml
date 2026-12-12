import QtQuick
import QtTest
import Grassfield.Ui

// An app's pull-down menu (MenuPopup): opened with the pointer no row is selected; opened from the keyboard its first selectable
// row is, as the shell's menus (UI audit of 2026-12-12, K9: the first row lit up under a click in the Store, Settings, Activity
// and Preview).
TestCase {
    id: tc

    name: "MenuPopup"
    width: 320
    height: 320
    visible: true
    when: windowShown

    MenuPopup {
        id: popup
        items: [{id: "head", text: "Header", enabled: false}, {id: "a", text: "First"}, {id: "b", text: "Second"}]
    }

    function menuOf(p) {
        return p.contentItem.children[0];
    }

    function cleanup() {
        popup.close();
        tryCompare(popup, "visible", false, 1000);
    }

    function test_openedWithThePointerNoRowIsSelected() {
        popup.openAt(10, 10);
        tryCompare(popup, "opened", true, 1000);
        compare(menuOf(popup).currentIndex, -1);
    }

    function test_openedFromTheKeyboardTheFirstSelectableRowIs() {
        popup.byKeyboard = true;
        popup.openAt(10, 10);
        tryCompare(popup, "opened", true, 1000);
        compare(menuOf(popup).currentIndex, 1, "the first row that can be chosen");
        popup.close();
        tryCompare(popup, "visible", false, 1000);
        compare(popup.byKeyboard, false, "back to the pointer's way once closed");
    }
}
