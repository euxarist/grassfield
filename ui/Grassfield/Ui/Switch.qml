import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T

// On/off switch (QtQuick.Templates Switch), the stock-Controls shaped sibling of Toggle: it toggles itself on a click, on
// Space, and by dragging the knob; `toggled()` reports a user change. Use Toggle where the host owns the value.
T.Switch {
    id: root


    // The window's device pixels per logical pixel (PixelGrid, ADR-0073).
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    property string accessibleName: ""
    // On, the track takes the selection colour, the fill of a checked box and a default button (ADR-0039 step 11, D-Q4); the
    // white knob is outlined in the fill's mark colour where it holds under 3:1 there (Accent.knobOutlined).
    // The accent only while the window looks key, inside an app window (Appearance.accentShown, UI audit 2026-11-05 U17).
    readonly property bool keyLook: Appearance.accentShown(root.Window.window, root.Window.active)
    readonly property bool knobOutlined: root.checked && root.keyLook && Accent.knobOutlined(String(Appearance.colors.knob), String(Appearance.colors.selection), Tokens.controlKnobMinContrast)

    // Whole device pixels at every scale (PixelGrid, ADR-0073): the track, the knob and its inset.
    implicitWidth: PixelGrid.snap(Tokens.controlToggleWidth, root.pixelRatio)
    implicitHeight: PixelGrid.snap(Tokens.controlToggleHeight, root.pixelRatio)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.CheckBox
    Accessible.name: root.accessibleName !== "" ? root.accessibleName : root.text
    // A hidden or disabled control ignores every activation path, assistive technology included.
    Accessible.onPressAction: if (root.visible && root.enabled)
        root.click()
    Accessible.onToggleAction: if (root.visible && root.enabled)
        root.click()

    // A hidden or disabled control that still holds the focus ignores its activation keys.
    Keys.onPressed: event => {
        if ((!root.visible || !root.enabled) && (ActivationKeys.activation(event.key)))
            event.accepted = true;
    }

    FocusGuard {}

    indicator: Item {
        width: root.width
        height: root.height
        opacity: Appearance.dimsDisabled(root) ? Tokens.materialDisabledOpacity : 1

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            // Off, light: black at control.toggleOffTrackOpacity (UI audit 2026-11-05 U35).
            color: root.checked ? (root.keyLook ? Appearance.colors.selection : Appearance.inactiveFill) : Appearance.withAlpha(Appearance.colors.fill, Appearance.dark ? Appearance.fillOpacity : Tokens.controlToggleOffTrackOpacity)
            // Increase Contrast outlines the track, as the other controls: the off track alone is barely apart from its backdrop.
            border.width: Appearance.increaseContrast ? PixelGrid.stroke(Tokens.controlBorderWidth, root.pixelRatio) : 0
            border.color: Appearance.withAlpha(Appearance.colors.materialBorder, Tokens.materialBorderOpacity)

            Behavior on color {
                // Not while the appearance changes: the control changes with its window, in one frame (UI audit of 2026-12-12, M1).
                enabled: !Appearance.switching
                ColorAnimation {
                    duration: Appearance.duration(Tokens.motionFast)
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Appearance.curve
                }
            }
        }

        Rectangle {
            readonly property real inset: PixelGrid.snapDown((root.height - height) / 2, root.pixelRatio)
            width: PixelGrid.snap(Tokens.controlToggleKnobWidth, root.pixelRatio)
            height: PixelGrid.snap(Tokens.controlToggleKnobHeight, root.pixelRatio)
            radius: height / 2
            y: inset
            x: PixelGrid.snap(inset + root.visualPosition * (root.width - width - 2 * inset), root.pixelRatio)
            color: Appearance.colors.knob
            // Increase Contrast outlines the knob too: white on a light track is 1.57:1 without it. On a fill where white holds
            // under 3:1, the fill's mark colour outlines it.
            border.width: Appearance.increaseContrast || root.knobOutlined ? PixelGrid.stroke(Tokens.controlBorderWidth, root.pixelRatio) : 0
            border.color: root.knobOutlined ? Appearance.colors.selectionText : Appearance.withAlpha(Appearance.colors.materialBorder, Tokens.materialBorderOpacity)

            // The knob's soft drop shadow, which sets it apart from a light off track (ADR-0039 step 28, G9
            // with Increase Contrast off): drawn under the knob (z -1).
            RectangularShadow {
                anchors.fill: parent
                z: -1
                radius: parent.radius
                blur: Tokens.controlKnobShadowBlur
                offset: Qt.vector2d(0, Tokens.controlKnobShadowOffsetY)
                color: Appearance.withAlpha(Appearance.colors.shadow, Tokens.controlKnobShadowOpacity)
            }

            // Under Reduce Motion the knob jumps to its side (ADR-0039 step 5).
            Behavior on x {
                enabled: !root.pressed && !Appearance.reduceMotion
                NumberAnimation {
                    duration: Appearance.duration(Tokens.motionFast)
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Appearance.curve
                }
            }
        }

        FocusRing {
            shapeRadius: height / 2
            visible: root.visualFocus
        }
    }

    // The track is the whole control: no label next to it.
    contentItem: Item {}
}
