import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/settings/qml" as SettingsQml

// The shared controls draw their edges on whole DEVICE pixels at every scale (ADR-0024, ADR-0073; docs/audits/ui-finesse-2026-10-25.md
// F5; UI audit of 2026-12-12, C2 and P): a rectangle, image, effect, shader or shape whose position or size in device pixels has a
// fraction is drawn as a soft half-tone column or row. scripts/dev/test.sh runs this file at QT_SCALE_FACTOR 1, 1.25 and 2 (the
// owner asked for 200 % on 12 December); the ratio is the window's (PixelGrid.ratio). Laid out as hosts lay them out (rows of
// text-sized controls, a menu with right-aligned shortcuts, the window lights), from origins on the device grid (multiples of 4
// logical pixels are whole at 1, 1.25 and 2). Items at opacity 0 are checked too (they fade in where they stand). Shadows are not
// (a blur has no edge). Text: Qt's scene graph puts glyph rows on device rows itself (measured 2026-12-12: a label at y 10 and at
// y 10.4 draws the same rows, native and Qt rendering, at 1 and 1.25), so a text's own position is free, but for one place: exactly
// between two device pixels the two edges of a letter are rounded apart and a column of it is lost ("M st" for "Mist", GF-RQ-301;
// measured 2026-12-29 with native text at 1.25: 60 words of 300 at 12.5 device pixels from a parent on the grid, none at 12 or 13). A
// Text there fails, and so does one under an enabled layer, which resamples it (the menu bar's shadowed labels, UI audit of
// 2026-12-12, P2).
// A slider's value-dependent fill and knob are not checked. The second half of the window holds the shared surfaces (UI audit of
// 2026-12-12, P9): the Popover with its tail on top and on a side, an AlertFrame with its buttons, a Sheet open in a window's
// content, and an app window's top (SidebarPanel, UnifiedToolbar over it and beside it with a ToolbarGroup and a SearchField, a
// titlebar-style toolbar). What draws is found by what it is (a QML type built on a Rectangle reports its own name).
TestCase {
    id: tc

    name: "PixelGrid"
    width: 1300
    height: 1120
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

        // Settings' rows (GF-RQ-301): what a row holds stands on the grid when the row does, and segments that share a width too.
        Column {
            x: 880
            y: 24
            // As SettingsPage stacks them.
            spacing: PixelGrid.snap(Tokens.settingsGroupGap, tc.ratio)
            SettingsQml.SettingsGroup {
                width: 400
                footnote: "What the group is for."
                SettingsQml.SettingsRow { title: "First"; Toggle { checked: false } }
            }
            SettingsQml.SettingsGroup {
                width: 400
                caption: "Windows"
                SettingsQml.SettingsRow { title: "Second"; Toggle { checked: false } }
            }
        }
        SettingsQml.SettingsGroup {
            id: rows
            x: 332
            y: 332
            width: 260
            SettingsQml.SettingsRow {
                title: "Material"
                SegmentedControl {
                    model: [{id: "o", text: "Opaque"}, {id: "m", text: "Mist"}, {id: "l", text: "Light Mist"}]
                    value: "m"
                }
            }
            SettingsQml.SettingsRow {
                title: "Grid"
                subtitle: "One line under it"
                Toggle { checked: true }
            }
            SettingsQml.SettingsRow { title: "Zoom"; symbol: "zoom-in"; navigation: true; valueText: "Off" }
            SettingsQml.SettingsRow { title: "Clock"; check: true; checkedState: true }
            SettingsQml.SettingsRow {
                title: "Double-click a title bar"
                ComboBox { inline: true; model: [{id: "a", text: "Automatic"}]; value: "a" }
            }
        }
        SegmentedControl {
            x: 880
            y: 240
            width: PixelGrid.snap(301, tc.ratio)
            fill: true
            prominent: true
            model: [{id: "a", text: "Last 24 Hours"}, {id: "b", text: "Last 10 Days"}, {id: "c", text: "All"}]
            value: "b"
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

        // The shared surfaces (UI audit of 2026-12-12, P9), one scene each, as their hosts lay them out.
        Item {
            id: surfaces
            y: 560
            width: 1300
            height: 560

            // A popover with its tail on top (the menu bar's) and one with its tail on a side, the tip at a whole position that is
            // not on the grid at 1.25 once the tail's half width is taken off.
            Popover {
                id: popTop
                objectName: "popoverScene"
                x: 24
                y: 40
                width: 240
                height: 120
                tailEdge: "top"
                tailAt: 61

                Text {
                    x: Tokens.spacingLg
                    y: Tokens.spacingLg
                    text: "Now Playing"
                }
            }
            Popover {
                x: 40
                y: 200
                width: 220
                height: 104
                tailEdge: "left"
                tailAt: 37
            }

            AlertFrame {
                id: alertScene
                objectName: "alertScene"
                x: 300
                y: 24
                entrance: false

                Text {
                    width: parent.width
                    textFormat: Text.PlainText
                    font.bold: true
                    text: "Move to the Bin?"
                }
                Text {
                    width: parent.width
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    text: "The item is moved to the Bin."
                }

                footer: AlertButtons {
                    width: parent.width

                    Button {
                        text: "Cancel"
                    }
                    Button {
                        primary: true
                        text: "Move"
                    }
                }
            }

            // A sheet in a window's content (its own size, an odd width so its centred panel is not whole by chance).
            Item {
                x: 640
                y: 24
                width: 620
                height: 300

                Sheet {
                    id: sheetScene
                    title: "Rename"
                    message: "Enter a new name for the item."
                    withField: true
                    confirmText: "Rename"
                }
            }

            // An app window's top: the sidebar edge to edge, its toolbar over it, the content's toolbar beside it with leading
            // items, a title and a search field.
            Item {
                id: windowScene
                x: 24
                y: 340
                width: 900
                height: 200

                SidebarPanel {
                    id: sidebarScene
                    width: Tokens.filesSidebarWidth
                    height: parent.height
                }
                UnifiedToolbar {
                    width: sidebarScene.width
                    edges: "left"
                    showTitle: false
                }
                UnifiedToolbar {
                    id: toolbarScene
                    x: sidebarScene.width
                    width: parent.width - sidebarScene.width
                    edges: "right"
                    title: "Documents"
                    leading: [
                        ToolbarGroup {
                            ToolButton { capsule: true; iconName: "go-previous"; accessibleName: "Back" }
                            ToolButton { capsule: true; iconName: "go-next"; accessibleName: "Forward" }
                        }
                    ]
                    trailing: [
                        SearchField { width: 180; toolbar: true }
                    ]
                }
                UnifiedToolbar {
                    y: 120
                    width: 520
                    style: "titlebar"
                    title: "Show Card"
                }
            }
        }
    }

    // The window's ratio, as every component reads it.
    readonly property real ratio: PixelGrid.ratio(scene.Window.window, Screen.devicePixelRatio)

    function frac(v) {
        return !PixelGrid.onGrid(v, tc.ratio);
    }

    // Exactly between two device pixels: where a text loses a column or a row of a letter (see the head of this file).
    function half(v) {
        const d = v * tc.ratio;
        return Math.abs(d - Math.floor(d) - 0.5) < 0.005;
    }

    // What an item draws, by what it is rather than by its class name: a QML type built on a Rectangle (FieldFrame, RimmedCapsule)
    // or a Shape (a glyph) reports its own name, so the name alone missed every one of them before the UI audit of 2026-12-12, P9.
    function kind(item) {
        const s = String(item);
        if (s.indexOf("QQuickTextInput") === 0 || s.indexOf("QQuickTextEdit") === 0 || "cursorVisible" in item)
            return "";
        if ("border" in item && "gradient" in item && "radius" in item)
            return "QQuickRectangle";
        if ("fragmentShader" in item)
            return "QQuickShaderEffect";
        if ("blurEnabled" in item && "source" in item)
            return "QQuickMultiEffect";
        if ("preferredRendererType" in item)
            return "QQuickShape";
        if ("sourceSize" in item && "fillMode" in item && "paintedWidth" in item)
            return "QQuickImage";
        if ("textFormat" in item && "paintedWidth" in item && "elide" in item)
            return "QQuickText";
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
                else if (item.text.length > 0 && (half(p.x) || half(p.y)))
                    out.push("text '" + item.text + "' on half a device pixel at " + p.x + "," + p.y + " in " + String(item.parent).split("(")[0]);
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
        if (!sheetScene.visible)
            sheetScene.open();
        // The sheet's drop-in and the alert's entrance are over.
        wait(Tokens.motionSlow + Tokens.motionPanel);
        // A progress line glides to its value when it is made: measured once it rests.
        for (const l of [bar.contentItem, horizon])
            tryVerify(() => Math.abs(findChild(l, "horizonFill").width - l.fillWidth) < 1e-6, 1000, "the line rests at its value");
        const out = [];
        offGrid(scene, out, false);
        compare(out.length, 0, "drawn off the device pixel grid at " + tc.ratio + ": " + out.join("; "));
    }

    // The shared surfaces' scenes are drawn when the walk runs (a scene that is hidden would pass by drawing nothing).
    function test_theSurfaceScenesAreShown() {
        if (!sheetScene.visible)
            sheetScene.open();
        verify(sheetScene.visible, "the sheet is open");
        verify(popTop.outline.visible, "the popover's body and tail are one shape");
        verify(alertScene.visible && alertScene.height > 0);
        verify(sidebarScene.visible && toolbarScene.visible);
        // A sheet's panel, an alert and a toolbar group: whole device pixels high.
        verify(!frac(alertScene.height), "alert height " + alertScene.height);
        verify(!frac(toolbarScene.height), "toolbar height " + toolbarScene.height);
    }

    // The ratio is the window's, and the scale this run asked for (QT_SCALE_FACTOR).
    // Along a side whose length is not a whole number of device pixels, the surface's own pixels count.
    function test_axisRatio() {
        compare(PixelGrid.axisRatio(690, 1.25), 863 / 690);
        compare(PixelGrid.axisRatio(688, 1.25), 1.25);
        compare(PixelGrid.axisRatio(690, 2), 2);
        compare(PixelGrid.axisRatio(0, 1.25), 1.25, "no window yet");
        compare(PixelGrid.axisRatio(690, 0), 1, "no ratio known");
    }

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
