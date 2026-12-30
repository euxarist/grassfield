import QtQuick

// The clock (cahier des charges R-5.3.2, R-5.3.4, R-5.3.5; docs/design-system.md section 5; ADR-0068, ADR-0113): Grassfield Sans at
// the clock role, typography.clockSize (96, following Text Size, never density) and typography.clockWeight, its optical size following
// the size asked for (TextFace.axes), so a time shrunk to its tile keeps its shapes and its proportions. The digits are the face's tabular ones, so the time never moves sideways as it changes; the time is one
// text, so the face raises its colon between the digits. For the lock screen, the first run (docs/design-system.md section 5, "Clock")
// and the clock widget of the Feed, which sets a smaller `pixelSize` and a `fitWidth`: the size then shrinks until the time fits that
// width, never under typography.bodySize.
//
// Palette-free: the host gives `color` (the lock screen draws its dark palette whatever the appearance, ADR-0041 S4,
// tests/security/lock_palette.py), and nothing here reads the appearance. The host names it for assistive technologies; the text itself
// is ignored.
Item {
    id: root

    property string text: ""
    required property color color
    // The size asked for: the clock role by default.
    property int pixelSize: Tokens.typographyClockSize
    // Above 0: the width the time must fit in; the drawn size shrinks to it (the widget's tile).
    property real fitWidth: 0
    // The time's width at `pixelSize`.
    readonly property real naturalWidth: root.widthOf(sizing, root.text)
    // The size the time is drawn at.
    readonly property int drawnSize: root.fitWidth > 0 && root.naturalWidth > root.fitWidth ? Math.max(Tokens.typographyBodySize, Math.floor(root.pixelSize * root.fitWidth / root.naturalWidth)) : root.pixelSize
    readonly property var axes: TextFace.axes(root.pixelSize)
    readonly property var digits: ({
            "tnum": 1
        })

    // Read again when the font changes: a call alone would not follow it.
    function widthOf(m: FontMetrics, t: string): real {
        void m.font;
        return m.advanceWidth(t);
    }

    // The advance and not the ink, which a last digit may overrun: a time centred on its host stays where it is.
    implicitWidth: root.naturalWidth * root.drawnSize / root.pixelSize
    implicitHeight: time.implicitHeight

    // The time at the size asked for, measured before it is fitted.
    FontMetrics {
        id: sizing
        font.family: TextFace.family
        font.pixelSize: root.pixelSize
        font.weight: Tokens.typographyClockWeight
        font.variableAxes: root.axes
        font.features: root.digits
    }

    Text {
        id: time
        textFormat: Text.PlainText
        text: root.text
        color: root.color
        font.family: TextFace.family
        font.pixelSize: root.drawnSize
        font.weight: Tokens.typographyClockWeight
        font.variableAxes: root.axes
        font.features: root.digits
        Accessible.ignored: true
    }
}
