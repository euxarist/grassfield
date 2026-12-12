import QtQuick
import QtTest
import Grassfield.Ui

// The shared controls draw their edges on whole DEVICE pixels at every scale (ADR-0024, ADR-0073; docs/audits/ui-finesse-2026-10-25.md
// F5; UI audit of 2026-12-12, C2 and P): a rectangle, image, effect, shader or shape whose position or size in device pixels has a
// fraction is drawn as a soft half-tone column or row. scripts/dev/test.sh runs this file at QT_SCALE_FACTOR 1, 1.25 and 2 (the
// owner asked for 200 % on 12 December); the ratio is the window's (PixelGrid.ratio). Laid out as hosts lay them out (rows of
// text-sized controls, a menu with right-aligned shortcuts, the window lights), from origins on the device grid (multiples of 4
// logical pixels are whole at 1, 1.25 and 2). Items at opacity 0 are checked too (they fade in where they stand). Shadows are not
// (a blur has no edge). Text: Qt's scene graph puts glyph rows on device rows itself (measured 2026-12-12: a label at y 10 and at
// y 10.4 draws the same rows, native and Qt rendering, at 1 and 1.25), so a text's own position is free; what blurs a text is a
// layer that resamples it (the menu bar's shadowed labels, UI audit of 2026-12-12, P2): a Text under an enabled layer fails.
// A slider's value-dependent fill and knob are not checked.
TestCase {
    id: tc

    name: "PixelGrid"
    width: 900
    height: 560
    visible: true
    when: windowShown

    Item {
        id: scene
        anchors.fill: parent

        PopupMenu {
            id: menu
            x: 24
            y: 24
            currentIndex: 2
            model: [
                {id: "a", text: "About This Computer"},
                {separator: true},
                {id: "b", text: "Settings…", shortcut: "Ctrl+,"},
                {id: "c", text: "App Store…", enabled: false},
                {separator: true},
                {id: "d", text: "Recent Items", submenu: [{id: "x", text: "x"}]},
                {separator: true},
                {id: "f", text: "Sleep"},
                {id: "g", text: "Show Hidden Files", checked: true},
                {id: "h", text: "Lock Screen", shortcut: "Super+L", iconName: "lock"},
                {id: "i", text: "Log Out…", shortcut: "Shift+Super+Q"}
            ]
        }

        Column {
            x: 332
            y: 24
            spacing: 16

            Row {
                spacing: 12
                Button { text: "Cancel"; push: true }
                Button { text: "OK"; push: true; primary: true }
                Button { text: "Default" }
                Button { text: "Delete"; capsule: true }
            }
            Row {
                spacing: 16
                Toggle { checked: true }
                Switch { checked: false }
                CheckBox { id: check; checked: true; text: "Check" }
                RadioButton { checked: true; text: "Radio" }
            }
            SegmentedControl {
                model: [{id: "l", text: "Light"}, {id: "d", text: "Dark"}, {id: "a", text: "Auto"}]
                value: "l"
            }
            TextField { width: 220; text: "Field text" }
            SearchField { width: 220 }
            ComboBox { width: 180; model: [{id: "a", text: "Automatic"}]; value: "a" }
            // The settings-row pop-up at its own width: its disc's measured inset (3.5) is rounded onto the grid (ADR-0039 step 1).
            ComboBox { inline: true; model: [{id: "a", text: "Icon theme"}]; value: "a" }
            Row {
                spacing: 12
                WindowControls { style: "unified" }
                WindowControls { style: "titlebar" }
            }
        }

        // The horizon line (Q-53, docs/design-system.md section 12.22): a progress bar in its box, a bare line at a fraction of
        // its length, a still wait under no motion, and pages as dashes.
        Column {
            x: 24
            y: 400
            spacing: 16

            ProgressBar {
                id: bar
                width: 240
                // A box whole at 1, 1.25 and 2, as a host lays it out (Files' copy window gives it 8).
                height: 8
                from: 0
                to: 3
                value: 1
            }
            HorizonProgress {
                id: horizon
                width: 236
                value: 0.37
            }
            HorizonPager {
                count: 3
                current: 1
            }
        }

        Material {
            id: mist
            x: 600
            y: 332
            width: 260
            height: 180
            radius: 26
            mistClass: "panel"
        }
    }

    // The window's ratio, as every component reads it.
    readonly property real ratio: PixelGrid.ratio(scene.Window.window, Screen.devicePixelRatio)

    function frac(v) {
        return !PixelGrid.onGrid(v, tc.ratio);
    }

    function kind(item) {
        const s = String(item);
        const names = ["QQuickRectangle", "QQuickImage", "QQuickMultiEffect", "QQuickShaderEffect", "QQuickShape", "QQuickText"];
        for (let i = 0; i < names.length; i++) {
            if (s.indexOf(names[i]) === 0 && s.indexOf(names[i] + "Input") !== 0)
                return names[i];
        }
        return "";
    }

    function draws(item) {
        const k = kind(item);
        if (k === "QQuickRectangle")
            return (item.color.a > 0.01) || (item.border.width > 0 && item.border.color.a > 0.01);
        return k !== "";
    }

    function where(item, p) {
        return String(item).split("(")[0] + " at " + p.x + "," + p.y + " size " + item.width + "x" + item.height + " in "
            + String(item.parent).split("(")[0];
    }

    // A Rectangle that sets no border still reports Qt's default pen (1, opaque black), which it does not draw.
    function isShadow(item) {
        return String(item.objectName).toLowerCase().indexOf("shadow") >= 0 || String(item.parent).indexOf("QQuickRectangularShadow") === 0;
    }

    function offGrid(item, out, layered) {
        if (!item.visible || String(item).indexOf("Slider") === 0 || isShadow(item))
            return;
        const inLayer = layered || (item.layer !== undefined && item.layer.enabled);
        if (draws(item)) {
            const p = item.mapToItem(scene, 0, 0);
            if (kind(item) === "QQuickText") {
                if (inLayer && item.text.length > 0)
                    out.push("text '" + item.text + "' resampled by a layer in " + String(item.parent).split("(")[0]);
            } else if (frac(p.x) || frac(p.y) || frac(item.width) || frac(item.height)) {
                out.push(where(item, p) + (item.objectName ? " (" + item.objectName + ")" : ""));
            } else if (kind(item) === "QQuickRectangle" && item.border.width > 0 && item.border.color.a > 0.01 && !(item.border.width === 1 && String(item.border.color) === "#000000") && frac(item.border.width)) {
                out.push("border " + item.border.width + " of " + where(item, p) + (item.objectName ? " (" + item.objectName + ")" : ""));
            }
        }
        for (let i = 0; i < item.children.length; i++)
            offGrid(item.children[i], out, inLayer);
    }

    function test_sharedControlsDrawOnWholePixels() {
        wait(50);
        // A progress line glides to its value when it is made: measured once it rests.
        for (const l of [bar.contentItem, horizon])
            tryVerify(() => Math.abs(findChild(l, "horizonFill").width - l.fillWidth) < 1e-6, 1000, "the line rests at its value");
        const out = [];
        offGrid(scene, out, false);
        compare(out.length, 0, "drawn off the device pixel grid at " + tc.ratio + ": " + out.join("; "));
    }

    // The ratio is the window's, and the scale this run asked for (QT_SCALE_FACTOR).
    function test_theRatioIsTheWindows() {
        verify(scene.Window.window !== null);
        compare(tc.ratio, scene.Window.window.devicePixelRatio);
        compare(menu.pixelRatio === undefined ? tc.ratio : menu.pixelRatio, tc.ratio);
    }

    // The Mist's edge and rim are one device pixel at every scale (C2: half a logical pixel at 1.25 before ADR-0073).
    function test_theMistHairlineIsOneDevicePixel() {
        compare(Math.round(mist.hairline * tc.ratio * 1000) / 1000, 1);
    }

    function test_menuWidthIsWhole() {
        verify(!frac(menu.width), "menu width " + menu.width);
    }

    // Text is not checked by the walk above, but a left-aligned label whose origin has a fraction moves the whole line half a pixel:
    // the check box label (box 16 + measured gap 5.5) starts on a whole pixel. (A menu's right-aligned shortcut column keeps a whole
    // right edge instead, tst_popupmenu's test_shortcutsAlignRight: its origin follows the text width.)
    function test_checkBoxLabelStartsOnAWholePixel() {
        const p = check.contentItem.mapToItem(scene, 0, 0);
        verify(!frac(p.x), "check box label at " + p.x);
    }

    // The capsule sits on whole pixels in both rows (cahier des charges R-4.1.3): its inset and its offset from the row's top.
    function test_theCapsuleIsWhole() {
        compare(Tokens.windowCapsuleInsetUnified % 1, 0);
        compare(Tokens.windowCapsuleInsetTitlebar % 1, 0);
        compare(((Tokens.windowUnifiedHeight - Tokens.windowCapsuleHeight) / 2) % 1, 0);
        compare(((Tokens.windowTitlebarHeight - Tokens.windowCapsuleHeight) / 2) % 1, 0);
    }
}
