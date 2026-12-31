pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.services
import "lib/LockState.js" as LockState
import "services/LockClient.js" as Client

// While the security process publishes no lock state the UI reads locked, and now says so (stability audit of 2026-12-30, ST-L07
// and ST-C05). This probe plays the security process on the REAL LockClient (a dev session: no unit, so nothing is asked of
// systemd) and checks:
//   - no state: down and locked at once; the notice (what the menu bar's line follows) only after LockClient.js NOTICE_AFTER_MS;
//   - the notice changes nothing of the fail-closed reading: locked before it, with it, and as long as no fresh beat came;
//   - beats again: neither down nor noticed, unlocked;
//   - the beats stop (a security process that died): locked after LockState.STALE_MS, the notice NOTICE_AFTER_MS later;
//   - a dev session never offers Try Now and never tries the unit.
// Prints "lock-client-down: PASS" or the failures.
ShellRoot {
    id: root

    settings.watchFiles: false

    property int seq: 0
    property var failures: []

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures.push(name);
    }
    function state(): string {
        return "down " + LockClient.down + ", noticed " + LockClient.downNoticed + ", locked " + LockClient.locked + ", known " + LockClient.known + ", stale " + LockClient.stale;
    }
    function finish(): void {
        console.log(root.failures.length === 0 ? "lock-client-down: PASS" : "lock-client-down: FAIL " + root.failures.join("; "));
        Qt.exit(root.failures.length === 0 ? 0 : 1);
    }

    FileView {
        id: out
        path: LockClient.path
        atomicWrites: true
        printErrors: false
    }

    Timer {
        id: beater
        interval: LockState.HEARTBEAT_MS
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            root.seq++;
            out.setText(LockState.format("unlocked", root.seq, 4242, false, {}, false, false) + "\n");
        }
    }

    // The steps, by the clock (ms since the start).
    property real startedAt: Date.now()
    property int step: 0
    property real mark: 0
    Timer {
        interval: 250
        repeat: true
        running: true
        onTriggered: {
            const now = Date.now();
            const at = now - root.startedAt;
            if (root.step === 0 && at >= 1000) {
                root.check("a path", LockClient.path !== "");
                root.check("no state: down and locked, not yet said (" + root.state() + ")", LockClient.down && LockClient.locked && !LockClient.downNoticed);
                root.step = 1;
            } else if (root.step === 1 && at >= Client.NOTICE_AFTER_MS + 1500) {
                root.check("still no state: said, and still locked (" + root.state() + ")", LockClient.down && LockClient.locked && LockClient.downNoticed);
                root.check("a dev session offers no Try Now and tries no unit (" + LockClient.canTryNow + ", " + LockClient.restartTries + ")", !LockClient.canTryNow && LockClient.restartTries === 0);
                LockClient.tryNow();
                root.check("Try Now does nothing there, and never changes the reading (" + root.state() + ")", LockClient.down && LockClient.locked && LockClient.downNoticed);
                beater.start();
                root.step = 2;
                root.mark = now;
            } else if (root.step === 2 && now - root.mark >= 2 * LockState.HEARTBEAT_MS + 1500) {
                root.check("beats: neither down nor said, unlocked (" + root.state() + ")", !LockClient.down && !LockClient.downNoticed && !LockClient.locked);
                beater.stop();
                root.step = 3;
                root.mark = now;
            } else if (root.step === 3 && now - root.mark >= LockState.HEARTBEAT_MS + LockState.STALE_MS + 1500) {
                root.check("the beats stopped: down and locked, not yet said (" + root.state() + ")", LockClient.down && LockClient.locked && !LockClient.downNoticed);
                root.step = 4;
            } else if (root.step === 4 && now - root.mark >= LockState.HEARTBEAT_MS + LockState.STALE_MS + Client.NOTICE_AFTER_MS + 3000) {
                root.check("and said after the notice's wait (" + root.state() + ")", LockClient.down && LockClient.locked && LockClient.downNoticed);
                root.finish();
            }
        }
    }
}
