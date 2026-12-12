pragma ComponentBehavior: Bound
import QtQuick

// The grain of Highland Mist (cahier des charges § 5.2 "Grain", R-5.2.1; docs/design-system.md sections 4.1 and 4.4; ADR-0068):
// one tile of fractal noise (textures/mist-grain.png, mist.grainTile px, ui/tools/gen-mist-grain.py) sampled once per pixel and
// laid in window coordinates (the fragment's own position in the window, gl_FragCoord, in texels through `dpr`), so it
// stays fixed to the screen while what is under it changes, and while the surface itself slides or glides (nothing to
// measure: a moving surface never carries its grain along, R-7.7); it never animates. Inside an item drawn to a layer
// (layer.enabled, a ShaderEffectSource) the position is the layer's, so the grain moves with that layer. Inside the rounded shape
// of `radius`. One ShaderEffect, no layer (shaders/grain.frag).
//
// The host gives the grain's colour and strength (mist.grainLight / mist.grainDark at mist.grainStrengthLight / Dark) and hides
// it where the Mist has none (Opaque, Increase Contrast): Material gives its appearance's; the lock screen gives the dark Mist's,
// since it draws the dark palette whatever the appearance (ADR-0041 S4, tests/security/lock_palette.py). Nothing here reads the
// appearance.
ShaderEffect {
    id: root

    // Uniforms of shaders/grain.frag (their names match it).
    required property color grainColor
    required property real strength
    // Device pixels per texel: gl_FragCoord counts device pixels, and the tile is drawn without smoothing, so each texel covers a
    // whole number of them (PixelGrid.wholeRatio of the window's ratio, ADR-0073): one texel per device pixel under 1.5, a 2 × 2
    // block from 1.5 to 2. The screen's integer ratio gave a 4 px lattice or 2 × 2 blocks at 1.25 (UI audit of 2026-12-12, C2).
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    readonly property real dpr: PixelGrid.wholeRatio(root.pixelRatio)
    property real radius: 0
    readonly property size itemSize: Qt.size(root.width, root.height)
    readonly property real tile: Tokens.mistGrainTile
    readonly property Image grain: grainTile

    fragmentShader: Qt.resolvedUrl("shaders/grain.frag.qsb")

    Image {
        id: grainTile
        visible: false
        source: Qt.resolvedUrl("textures/mist-grain.png")
        smooth: false
    }
}
