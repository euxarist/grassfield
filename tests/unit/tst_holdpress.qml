pragma ComponentBehavior: Bound
import QtQuick
import QtTest

// shell/lib/HoldPress.qml: a press held for its time is a hold, and a plain click never is, even when the shell was busy between the
// press and the release (stability audit 2026-12-30, bench: a click on a Dock icon opened its menu). The stall is a loop on the interface
// thread, with the release waiting behind it as the compositor's event does.
TestCase {
    id: tc

    name: "HoldPress"
    width: 100
    height: 100
    visible: true
    when: windowShown

    property bool button: false
    property var box: null
    property var hold: null
    property int plainHeld: 0

    Component {
        id: plainTimer
        Timer {
            interval: 300
            running: tc.button
            onTriggered: ++tc.plainHeld
        }
    }
    SignalSpy {
        id: held
        signalName: "held"
    }

    function init(): void {
        tc.button = false;
        // The file as an inline component: its folder's module needs Quickshell, which it does not.
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl("../../shell/lib/HoldPress.qml"), false);
        xhr.send();
        const source = xhr.responseText;
        verify(source.indexOf("\nTimer {") > 0, "the file is read");
        tc.box = Qt.createQmlObject("import QtQuick\nItem { id: box; property bool button: false; property alias hold: made; component Hold: "
            + source.slice(source.indexOf("\nTimer {") + 1) + "\nHold { id: made; down: box.button; duration: 300 } }", tc, "HoldPress");
        tc.box.button = Qt.binding(() => tc.button);
        tc.hold = tc.box.hold;
        held.target = tc.hold;
        held.clear();
    }
    function cleanup(): void {
        held.target = null;
        tc.box.destroy();
    }
    function stall(ms: int): void {
        const end = Date.now() + ms;
        while (Date.now() < end) {}
    }

    function test_held(): void {
        tc.button = true;
        wait(200);
        compare(held.count, 0, "not before its time");
        tryCompare(held, "count", 1, 1000);
        verify(tc.hold.done, "the release is no click");
        wait(400);
        compare(held.count, 1, "once a press");
        tc.button = false;
        verify(tc.hold.done, "the release is still no click");
        tc.button = true;
        verify(!tc.hold.done, "the next press starts again");
    }

    function test_click(): void {
        tc.button = true;
        wait(100);
        tc.button = false;
        wait(500);
        compare(held.count, 0);
        verify(!tc.hold.done);
    }

    // A second click soon after a first: its time is its own.
    function test_two_clicks(): void {
        tc.button = true;
        wait(200);
        tc.button = false;
        tc.button = true;
        wait(200);
        compare(held.count, 0);
        tc.button = false;
    }

    function test_click_in_a_stall(): void {
        const plain = plainTimer.createObject(tc);
        tc.plainHeld = 0;
        tc.button = true;
        wait(20);
        stall(700);
        // The timers are due; the release is read in the next turn of the event loop.
        wait(0);
        Qt.callLater(() => tc.button = false);
        wait(400);
        compare(held.count, 0, "a click whose release waited is a click");
        verify(!tc.hold.done);
        compare(tc.plainHeld, 1, "the control: a plain timer takes it for a hold");
        plain.destroy();
    }

    // The compositor sent the release late: the menu is open, but the events' own clock says a click.
    function test_a_late_release_is_taken_back(): void {
        tc.button = true;
        tryCompare(held, "count", 1, 1000);
        tc.button = false;
        verify(!tc.hold.tookBack(0.3), "as long as the hold: held");
        verify(tc.hold.done);
        verify(tc.hold.tookBack(0.05), "a click");
        verify(!tc.hold.done);
        verify(!tc.hold.tookBack(0.05), "once");
    }

    function test_a_click_takes_nothing_back(): void {
        tc.button = true;
        wait(50);
        tc.button = false;
        verify(!tc.hold.tookBack(0.05), "nothing was held");
    }

    function test_a_hold_that_came_at_once(): void {
        tc.button = true;
        tc.button = false;
        verify(tc.hold.wasHeld(0.9), "its two ends came together: the clock says a hold");
        verify(!tc.hold.wasHeld(0.1));
    }
}
