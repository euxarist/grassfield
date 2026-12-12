import QtQuick

// Sprout from the source (owner decision Q-54; docs/design-system.md section 8): a Scale transform for an item that is born from
// a place (a menu from its title, a popover from its anchor, a Dock folder's panel from its tile). The host puts it in the item's
// `transform`, binds the item's opacity to `ink` and calls play() when the item appears:
//     transform: SproutScale { id: sprout; box: Qt.rect(0, 0, item.width, item.height); source: ... }
//     opacity: sprout.ink
// From a visible source (`source`, {x, y, w, h} in the item's own coordinates) it grows from motion.sproutFrom about the point of
// its box nearest the source's centre, rises past its size and settles in motion.sproutDuration on motion.curveSprout, while its
// ink reaches full in sprout.fadeDuration: drawn and taking input from its first frame (R-7.7: menus are instant). With no visible
// source, the fade alone; under Reduce Motion, a fade within motion.reducedMax and no scale (R-7.3). SproutPath holds the geometry.
Scale {
    id: root

    // The item's box in its own coordinates (0, 0, width, height).
    property rect box: Qt.rect(0, 0, 0, 0)
    // The source in the item's own coordinates, or null (no visible source).
    property var source: null

    readonly property string form: SproutPath.form(Appearance.reduceMotion, root.source)
    readonly property var at: SproutPath.origin(root.source, {x: root.box.x, y: root.box.y, w: root.box.width, h: root.box.height})
    // The growth, 1 at rest.
    property real grow: 1
    // The ink, for the host's opacity: 1 at rest.
    property real ink: 1
    readonly property bool running: growth.running || inking.running

    origin.x: root.at.x
    origin.y: root.at.y
    xScale: root.grow
    yScale: root.grow

    // Grows from the source and inks in (or only inks in), from the start.
    function play(): void {
        growth.stop();
        inking.stop();
        root.grow = SproutPath.startScale(root.form, Tokens);
        root.ink = 0;
        if (root.form === "sprout")
            growth.start();
        inking.start();
    }

    // At rest at once (the item is taken away, or shown again while it was already drawn).
    function settle(): void {
        growth.stop();
        inking.stop();
        root.grow = 1;
        root.ink = 1;
    }

    property NumberAnimation growth: NumberAnimation {
        target: root
        property: "grow"
        to: 1
        duration: Tokens.motionSproutDuration
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Tokens.motionCurveSprout
    }

    property NumberAnimation inking: NumberAnimation {
        target: root
        property: "ink"
        to: 1
        duration: SproutPath.fadeDuration(root.form, Tokens)
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Appearance.curve
    }
}
