pragma ComponentBehavior: Bound
import QtQuick

// The horizon line as progress (owner decision Q-53, cahier des charges section 13; docs/design-system.md section 12.22): the
// Dock's 2 px line is the form of every progress and every wait, from the Dock to the apps. A line horizon.thickness thick, in
// whole device pixels (PixelGrid, ADR-0073), with round ends of half its thickness; the filled part in colors.accentLine, its
// track the same colour at horizon.trackOpacity. Three forms:
//   - determinate (`value`, 0 to 1): the filled part grows from the start to the value, gliding in motion.normal;
//   - indeterminate: a segment of horizon.sweepFraction crosses the line in horizon.sweepDuration;
//   - waiting (`waiting`, a spring-loaded drop target): the line fills from empty to full over `waitDuration`, at the clock's
//     pace: its length is the time left before the target opens.
// Reduce Motion: a value changes at once, the indeterminate line and the wait are a still full line, which fades in within
// motion.reducedMax. Never along the top of a window (Q-44), never alone: the host shows a number, a length or a word with it.
Item {
    id: root

    // Done, from 0 to 1 (determinate).
    property real value: 0
    // No count yet: the segment crosses the line.
    property bool indeterminate: false
    // A wait of known length: the line fills over `waitDuration` from the moment this turns true; false empties it at once.
    property bool waiting: false
    property int waitDuration: Tokens.dropSpringDelay
    // The filled part's colour: the horizon line's; a host on a surface where it does not hold may pass its own.
    property color color: Appearance.colors.accentLine
    // The line's logical thickness; drawn as whole device pixels (`drawnThickness`).
    property real thickness: Tokens.horizonThickness
    property string accessibleName: ""
    // The window's device pixels per logical pixel (PixelGrid, ADR-0073).
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)

    // The indeterminate segment is moving (it stops with Reduce Motion and while hidden).
    readonly property bool sweeping: root.indeterminate && !root.waiting && root.visible && !Appearance.reduceMotion
    readonly property real drawnThickness: PixelGrid.stroke(root.thickness, root.pixelRatio)
    readonly property real lineWidth: PixelGrid.snapDown(root.width, root.pixelRatio)
    // The wait's progress, 0 to 1 (driven by `waitFill`).
    property real waitProgress: 0
    // What is filled, 0 to 1: the value, the wait's progress, or all of it (a still line under Reduce Motion).
    readonly property real filled: {
        if (root.waiting)
            return Appearance.reduceMotion ? 1 : root.waitProgress;
        if (root.indeterminate)
            return Appearance.reduceMotion ? 1 : Tokens.horizonSweepFraction;
        return Math.max(0, Math.min(1, root.value));
    }
    // The filled part's length: whole device pixels, never shorter than the line is thick once anything is filled.
    readonly property real fillWidth: root.filled <= 0 ? 0 : Math.max(root.drawnThickness, PixelGrid.snap(root.filled * root.lineWidth, root.pixelRatio))

    implicitWidth: Tokens.controlSliderDefaultWidth
    // Whole device pixels, so a column of lines and controls stays on the grid.
    implicitHeight: root.drawnThickness
    Accessible.role: Accessible.ProgressBar
    Accessible.name: root.accessibleName

    onWaitingChanged: {
        waitFill.stop();
        root.waitProgress = 0;
        if (root.waiting && !Appearance.reduceMotion)
            waitFill.start();
    }

    // The wait fills at the clock's pace: the line's length is the time left (tests/ci/motion_curves.py lists this file with the
    // Overview's progress as the two linear motions).
    // retarget-ok: each wait is a new wait: onWaitingChanged empties the line (waitProgress 0) before it starts the fill
    NumberAnimation {
        id: waitFill
        target: root
        property: "waitProgress"
        from: 0
        to: 1
        duration: root.waitDuration
        easing.type: Easing.Linear
    }

    Item {
        id: line
        objectName: "horizonLine"
        width: root.lineWidth
        height: root.drawnThickness
        // On a device row, centred in the host's box.
        y: PixelGrid.snap((root.height - root.drawnThickness) / 2, root.pixelRatio)
        clip: root.sweeping
        opacity: (Appearance.dimsDisabled(root) ? Tokens.materialDisabledOpacity : 1) * line.shown
        // The still line of a wait under Reduce Motion fades in within motion.reducedMax; otherwise it is there at once.
        property real shown: 1

        Rectangle {
            id: track
            objectName: "horizonTrack"
            anchors.fill: parent
            radius: height / 2
            color: Appearance.withAlpha(root.color, Tokens.horizonTrackOpacity)
        }

        Rectangle {
            id: fill
            objectName: "horizonFill"
            visible: root.fillWidth > 0
            x: root.sweeping ? fill.sweepX : 0
            width: root.fillWidth
            height: parent.height
            radius: height / 2
            color: root.color

            // The segment's place while it crosses: from just before the start to just past the end.
            property real sweepX: 0

            Behavior on width {
                enabled: !root.indeterminate && !root.waiting && !Appearance.reduceMotion
                NumberAnimation {
                    duration: Appearance.duration(Tokens.motionNormal)
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Appearance.curve
                }
            }

            NumberAnimation on sweepX {
                running: root.sweeping
                loops: Animation.Infinite
                from: -fill.width
                to: root.lineWidth
                duration: Tokens.horizonSweepDuration
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Appearance.curve
            }
        }

        states: State {
            name: "stillWait"
            when: root.waiting && Appearance.reduceMotion
        }
        transitions: Transition {
            to: "stillWait"
            // retarget-ok: it runs only as a wait begins under Reduce Motion, where an empty line becomes the full still one
            NumberAnimation {
                target: line
                property: "shown"
                from: 0
                to: 1
                duration: Appearance.duration(Tokens.motionFast)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Appearance.curve
            }
        }
    }
}
