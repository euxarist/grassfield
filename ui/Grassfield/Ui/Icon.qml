pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects

// Themed symbolic icon: the branding SVGs are monochrome black and are recolored at runtime.
Item {
    id: root

    // File name without extension in branding/icons/symbolic, e.g. "wifi-3" (written by branding/glyphs/build.py from names.txt).
    property string name: ""
    property color color: Appearance.glyphTint(root)
    // The bold weight (icons-bar/, a line of 2.25 against the regular 1.75 on the 24 grid, R-4.9.2): the menu bar's status glyphs.
    property bool heavy: false
    property real size: Tokens.menubarIconSize
    // Symbols follow Text Size with the text they accompany (docs/design-system.md section 10; finish plan J3): a row's, a
    // menu's or a sidebar's symbol is drawn at its optical size (16, 20, 24) times Appearance.textScale, rounded to whole device
    // pixels below. A symbol larger than the largest optical size (control.textSymbolMax) is a picture and keeps its size. Fixed chrome whose box does not follow Text Size (a tool button, a check box, the Dock,
    // a preview at a fixed scale) sets it false and keeps `size`; the menu bar's bold glyphs are given the size that has room in the
    // bar, which is 24 px at every Text Size (MenuBar.qml, glyphSize).
    property bool followsText: !root.heavy
    // The size asked for, after Text Size: `size`, or `size` times the text scale.
    readonly property real scaledSize: root.followsText ? Appearance.symbolSize(root.size) : root.size
    // Overridable so that an installed layout can point at its own icon directory.
    // `icons` is a symlink to branding/icons/symbolic in the repo and a real directory once installed.
    property url directory: Qt.resolvedUrl(root.heavy ? "icons-bar/" : "icons/")

    // The window's device pixels per logical pixel (PixelGrid, ADR-0073). The glyph is decoded at the size it is drawn in device
    // pixels and drawn in a box of whole device pixels, one texel per pixel (UI audit of 2026-12-12, P10: a fixed 2x decode reduced
    // by mipmaps made the template's strokes miss the pixels at 1 and 1.25). An SVG's sourceSize counts device pixels.
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    readonly property int devicePixels: PixelGrid.devicePixels(root.scaledSize, root.pixelRatio)
    readonly property real drawnSize: root.devicePixels / root.pixelRatio
    // The directory holds the drawing for 24 px, its 20/ and 16/ those for the two other sizes: the one whose lines fall on the
    // device pixels is taken (PixelGrid.symbolDrawing).
    readonly property int drawing: PixelGrid.symbolDrawing(root.devicePixels)

    // The box as drawn: whole device pixels, so a host that centres the icon puts it on the grid when the room around it is even.
    implicitWidth: root.drawnSize
    implicitHeight: root.drawnSize
    Accessible.role: Accessible.Graphic
    Accessible.ignored: true

    Image {
        id: glyph
        anchors.fill: parent
        source: root.name !== "" ? root.directory + (root.drawing === 24 ? "" : root.drawing + "/") + root.name + ".svg" : ""
        sourceSize: Qt.size(root.devicePixels, root.devicePixels)
        fillMode: Image.PreserveAspectFit
        smooth: true
        visible: false
    }

    // The glyph in its colour: one ShaderEffect sampling the Image's own texture (shaders/glyph.frag), no offscreen pass. A
    // MultiEffect did this before; with the Image's PreserveAspectFit it took a ShaderEffectSource, so one FBO and one more
    // pass per icon (audit B-07). The effect covers the painted image only, so the texture is not stretched.
    ShaderEffect {
        id: tinted
        x: PixelGrid.snap((root.width - width) / 2, root.pixelRatio)
        y: PixelGrid.snap((root.height - height) / 2, root.pixelRatio)
        width: PixelGrid.snap(glyph.paintedWidth * root.drawnSize / Math.max(1, root.width), root.pixelRatio)
        height: PixelGrid.snap(glyph.paintedHeight * root.drawnSize / Math.max(1, root.height), root.pixelRatio)
        visible: glyph.status === Image.Ready && !tinted.failed && !root.software
        // Dev-only glyph mask (Appearance.devGlyphMode, tests/visual): a hidden marker colour hides the icon. Never true in
        // production. Otherwise the colour's alpha is the item's opacity (the ink itself is opaque).
        opacity: Appearance.devGlyphMode === "hidden" && Appearance.isGlyphMarker(root.color) ? 0 : root.color.a
        // Uniforms (names match shaders/glyph.frag).
        readonly property var source: glyph
        readonly property color ink: Qt.rgba(root.color.r, root.color.g, root.color.b, 1)
        fragmentShader: root.shaderUrl
        readonly property bool failed: tinted.status === ShaderEffect.Error
        onFailedChanged: {
            if (tinted.failed)
                console.warn("Icon: the glyph shader failed to load, glyphs are drawn by MultiEffect: " + tinted.log);
        }
    }

    // The compiled shader; overridable for tests of the failure path.
    property url shaderUrl: Qt.resolvedUrl("shaders/glyph.frag.qsb")

    // Qt Quick's software renderer runs no shader and says nothing of it (GF-RQ-006). It is what a machine without a usable graphics
    // driver falls back to, and what the offscreen tests draw with.
    readonly property bool software: root.GraphicsInfo.api === GraphicsInfo.Software

    // Only when the shader cannot run: Qt's own tinted image under the software renderer, else the former MultiEffect (brightness
    // lifts the black glyph to white, colorization tints it).
    Loader {
        anchors.fill: parent
        active: tinted.failed || root.software
        sourceComponent: root.software ? softwareGlyph : effectGlyph
    }

    Component {
        id: effectGlyph
        MultiEffect {
            source: glyph
            autoPaddingEnabled: false
            brightness: 1.0
            colorization: 1.0
            colorizationColor: tinted.ink
            opacity: tinted.opacity
        }
    }

    Component {
        id: softwareGlyph
        Item {
            // By its file's name: a session with a graphics driver never loads it, nor the Qt module it needs.
            Loader {
                x: tinted.x
                y: tinted.y
                width: tinted.width
                height: tinted.height
                source: "IconSoftware.qml"
                onLoaded: {
                    const drawn = item as IconSoftware;
                    drawn.source = Qt.binding(() => glyph.source);
                    drawn.visible = Qt.binding(() => glyph.status === Image.Ready);
                    drawn.sourceSize = Qt.binding(() => glyph.sourceSize);
                    drawn.color = Qt.binding(() => tinted.ink);
                    drawn.opacity = Qt.binding(() => tinted.opacity);
                }
            }
        }
    }
}
