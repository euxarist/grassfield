import QtQuick
import QtQuick.Templates as T

// Progress bar (QtQuick.Templates ProgressBar) drawn as the horizon line (owner decision Q-53; docs/design-system.md section
// 12.22): HorizonProgress, centred in the control's box (control.progressHeight, the room a bar takes in a row; a host may give it
// more), the filled part in colors.accentLine over its track. Determinate from `from` to `to`; `indeterminate` sends the line's
// segment across it (a still full line with Reduce Motion). The host shows the amount in words beside it (Q-53: never alone).
T.ProgressBar {
    id: root

    // The window's device pixels per logical pixel (PixelGrid, ADR-0073).
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    property string accessibleName: ""
    // The indeterminate segment is moving (it stops with Reduce Motion and while hidden).
    readonly property bool sweeping: line.sweeping

    implicitWidth: Tokens.controlSliderDefaultWidth
    implicitHeight: Tokens.controlProgressHeight
    Accessible.role: Accessible.ProgressBar
    Accessible.name: root.accessibleName

    background: null

    contentItem: HorizonProgress {
        id: line
        value: root.visualPosition
        indeterminate: root.indeterminate
        pixelRatio: root.pixelRatio
        Accessible.ignored: true
    }
}
