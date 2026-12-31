pragma ComponentBehavior: Bound
import QtQuick

// Pages as dashes on the horizon line (owner decision Q-53; docs/design-system.md section 12.22): one dash of horizon.pagerDash
// per page, the shown page's horizon.pagerDashShown long and in colors.accentLine, the others in the surface's secondary ink
// (`restColor`), horizon.pagerThickness thick (the Dock's line under an open app), horizon.pagerGap apart. The page is told by
// the dash's length, never by colour alone (R-8.4), and never by a dot. Horizontal (the Store's carousels) or vertical (the Apps
// panel's pages, a line of dashes along its edge). A click on a dash picks its page; the keys stay with the host. Hidden with a
// single page.
Item {
    id: root

    property int count: 0
    property int current: 0
    // What a page is, for assistive technologies ("Featured", "Apps").
    property string label: ""
    property bool vertical: false
    // The other pages' ink: the window's secondary text colour (4.7:1, more than A2's 3:1 for a glyph); a host on the Mist passes
    // the Mist's.
    property color restColor: Appearance.windowSecondary
    property color shownColor: Appearance.colors.accentLine
    // The window's device pixels per logical pixel (PixelGrid, ADR-0073).
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)

    signal picked(int index)

    implicitWidth: root.vertical ? Tokens.densityMinHit : flow.implicitWidth
    implicitHeight: root.vertical ? flow.implicitHeight : Tokens.densityMinHit
    visible: root.count > 1
    Accessible.role: Accessible.PageTabList
    Accessible.name: root.label

    Grid {
        id: flow
        anchors.centerIn: parent
        columns: root.vertical ? 1 : Math.max(1, root.count)
        spacing: Tokens.horizonPagerGap

        Repeater {
            model: root.count

            // Each dash in a target of density.minHit across the line and at least as long as the dash (R-5.4.3).
            Item {
                id: page
                required property int index
                readonly property bool shown: page.index === root.current
                readonly property real length: page.shown ? Tokens.horizonPagerDashShown : Tokens.horizonPagerDash
                width: root.vertical ? Tokens.densityMinHit : dash.width
                height: root.vertical ? Math.max(Tokens.densityMinHit, Tokens.horizonPagerDashShown) : Tokens.densityMinHit
                Accessible.role: Accessible.PageTab
                Accessible.name: qsTr("%1 %2 of %3").arg(root.label).arg(page.index + 1).arg(root.count)
                Accessible.selected: page.shown
                Accessible.onPressAction: root.picked(page.index)

                Rectangle {
                    id: dash
                    objectName: "horizonDash"
                    readonly property real thickness: PixelGrid.stroke(Tokens.horizonPagerThickness, root.pixelRatio)
                    x: root.vertical ? PixelGrid.snap((parent.width - width) / 2, root.pixelRatio) : 0
                    y: PixelGrid.snap((parent.height - height) / 2, root.pixelRatio)
                    width: root.vertical ? dash.thickness : page.length
                    height: root.vertical ? page.length : dash.thickness
                    radius: dash.thickness / 2
                    color: page.shown ? root.shownColor : root.restColor

                    Behavior on width {
                        enabled: !Appearance.reduceMotion && !root.vertical
                        NumberAnimation {
                            duration: Appearance.duration(Tokens.motionFast)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: Appearance.curve
                        }
                    }
                    Behavior on height {
                        enabled: !Appearance.reduceMotion && root.vertical
                        NumberAnimation {
                            duration: Appearance.duration(Tokens.motionFast)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: Appearance.curve
                        }
                    }
                }

                TapHandler {
                    longPressThreshold: 0
                    onTapped: root.picked(page.index)
                }
            }
        }
    }
}
