import QtQuick

// The chevron of a toolbar's Back and Forward: the one chevron (branding/icons/symbolic/chevron-right.svg) at its large size, the
// tool glyph size (control.toolIconSize, 20), so it has the stroke and the weight of every other toolbar glyph. It was drawn as
// a Shape of its own (8 x 14, a 1.5 stroke) beside the symbol (UI audit of 2026-12-12, T2: one chevron, two sizes). `forward`
// points it right; Back is the same drawing turned half a turn (the chevron is symmetric about its middle row).
Icon {
    id: root

    property bool forward: false

    name: "chevron-right"
    size: Tokens.toolbarNavChevronSize
    // Toolbar chrome: the button's box does not follow Text Size, so neither does its glyph.
    followsText: false
    rotation: root.forward ? 0 : 180
    color: Appearance.colors.text
}
