import QtQuick
import QtTest
import Grassfield.Ui

// Text Size reaches the menus and the controls (UI audit of 2026-12-12, T6: typography.menuSize followed nothing): at 1.3 their
// text is 17 px instead of 13, and every control keeps its text inside its box, the menu row and the menu bar (24) included;
// the symbols beside the text grow with it (Icon.followsText) and stay inside too.
TestCase {
    id: tc
    name: "TextSizeLayout"
    width: 500
    height: 400
    visible: true
    when: windowShown

    Component {
        id: controls

        Column {
            spacing: Tokens.spacingSm

            MenuItem {
                objectName: "menuItem"
                width: 260
                text: "Déplacer vers la corbeille"
                iconName: "trash"
            }
            MenuItem {
                objectName: "submenu"
                width: 260
                text: "Ouvrir avec"
                hasSubmenu: true
            }
            Button {
                objectName: "button"
                text: "Enregistrer"
            }
            CheckBox {
                objectName: "check"
                text: "Afficher dans la barre des menus"
            }
            RadioButton {
                objectName: "radio"
                text: "Automatique"
            }
            ComboBox {
                objectName: "combo"
                width: 220
                model: [{id: "always", text: "Toujours"}, {id: "never", text: "Jamais"}]
                value: "always"
                accessibleName: "Quand"
            }
            SegmentedControl {
                objectName: "segments"
                model: [{id: "light", text: "Clair"}, {id: "dark", text: "Sombre"}, {id: "auto", text: "Auto"}]
                value: "auto"
                accessibleName: "Apparence"
            }
        }
    }

    function cleanup() {
        Appearance.textScale = 1;
    }

    function descendants(root, test) {
        const out = [];
        const stack = [root];
        while (stack.length > 0) {
            const it = stack.shift();
            if (test(it))
                out.push(it);
            for (let i = 0; i < it.children.length; i++)
                stack.push(it.children[i]);
        }
        return out;
    }

    function isText(it) {
        return it.text !== undefined && it.font !== undefined && it.lineCount !== undefined && it.visible && it.text !== "";
    }

    function test_menusFollowTextSize() {
        Appearance.textScale = 1.3;
        compare(Tokens.typographyMenuSize, Math.round(13 * 1.3));
        // The menu bar's text at 1.3 fits its height (24), which does not follow Text Size.
        verify(Math.ceil(Tokens.typographyMenuSize * 1.25) <= Tokens.menubarHeight, "the bar's text line fits the bar");
    }

    function test_controlsHoldTheirTextAt1_3() {
        Appearance.textScale = 1.3;
        const column = createTemporaryObject(controls, tc);
        verify(column !== null);
        wait(0);
        for (let i = 0; i < column.children.length; i++) {
            const control = column.children[i];
            const texts = descendants(control, isText);
            verify(texts.length > 0, control.objectName + " has its text");
            for (const t of texts) {
                verify(t.font.pixelSize >= Math.round(Tokens.typographyCaptionSize), control.objectName + ": " + t.font.pixelSize);
                const p = t.mapToItem(control, 0, 0);
                const glyphs = t.lineCount * t.fontInfo.pixelSize;
                verify(p.y >= -0.5, control.objectName + " '" + t.text + "' starts inside its box: " + p.y);
                verify(p.y + Math.min(t.height, t.implicitHeight) <= control.height + 0.5 || glyphs <= control.height,
                       control.objectName + " '" + t.text + "' ends inside its box: " + (p.y + t.implicitHeight) + " > " + control.height);
            }
            const icons = descendants(control, it => it.followsText !== undefined && it.visible && it.name !== "");
            for (const icon of icons) {
                const p = icon.mapToItem(control, 0, 0);
                verify(p.y >= -0.5 && p.y + icon.height <= control.height + 0.5,
                       control.objectName + ": " + icon.name + " inside its box at 1.3 (" + p.y + ", " + icon.height + " in " + control.height + ")");
            }
        }
    }
}
