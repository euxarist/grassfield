import QtQuick

// A press held for `duration` ms: held(), once a press, while the button is still down. For a press whose click means something else
// (a Dock icon, an item of Apps). The time runs while the shell is busy too: when it answers again the timer may come before the
// release that waits behind it, and a plain click became the Dock's menu or the delete mode (stability audit 2026-12-30, bench; Qt's own
// longPressed and pressAndHold do that). So the last tenth of the time is a second look: it starts once the shell answers, and by its
// end a release that waited has been read.
Timer {
    id: root

    required property bool down
    required property int duration
    // This press was held: its release is no click. Until the next press.
    property bool done: false
    property bool lastLook: false
    signal held

    // The release came, and the press it ends took `seconds` by the events' own clock (eventPoint.timeHeld): was it a click after all?
    // The compositor itself can be the late one: held() came before a release it had not sent yet.
    function tookBack(seconds: real): bool {
        if (!root.done || seconds * 1000 >= root.duration)
            return false;
        root.done = false;
        return true;
    }

    // The other way round: a press held long enough by that clock, whose two ends came too close together for held().
    function wasHeld(seconds: real): bool {
        return !root.done && seconds * 1000 >= root.duration;
    }

    interval: root.lastLook ? root.look : root.duration - root.look
    readonly property int look: Math.ceil(root.duration / 10)

    onDownChanged: {
        root.stop();
        if (!root.down)
            return;
        root.done = false;
        root.lastLook = false;
        root.start();
    }
    onTriggered: {
        if (!root.down)
            return;
        if (!root.lastLook) {
            root.lastLook = true;
            root.start();
            return;
        }
        root.done = true;
        root.held();
    }
}
