import QtQuick
import QtTest
import Grassfield.Ui

// A click whose release waits behind a slow frame is still a click (stability audit 2026-12-30, bench): Qt's TapHandler makes a long
// press of it after 0.8 s, and says no tap, unless longPressThreshold is 0 (tests/ci/tap_handlers.py asks for it everywhere).
TestCase {
    id: tc

    name: "HeldClick"
    width: 200
    height: 100
    visible: true
    when: windowShown

    property int plain: 0

    HorizonPager {
        id: pager
        x: 20
        y: 20
        count: 3
    }
    Rectangle {
        id: control
        x: 100
        y: 20
        width: 40
        height: 40
        TapHandler {
            onTapped: ++tc.plain
        }
    }
    SignalSpy {
        id: picked
        target: pager
        signalName: "picked"
    }

    function hold(item: var, x: real, y: real): void {
        mousePress(item, x, y);
        wait(1200);
        mouseRelease(item, x, y);
        wait(50);
    }

    function test_held() {
        hold(pager, pager.width / 2, pager.height / 2);
        compare(picked.count, 1, "a page is picked, however long the press");
        hold(control, 20, 20);
        compare(tc.plain, 0, "the control: without longPressThreshold the same press is no tap");
    }
}
