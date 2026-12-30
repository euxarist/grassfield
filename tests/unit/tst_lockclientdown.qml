import QtQuick
import QtTest
import "../../shell/services/LockClient.js" as Client

// Shell layer: what the UI does while the security process publishes no lock state (shell/services/LockClient.js and
// LockClient.qml; stability audit of 2026-12-30, ST-L07 and ST-C05): its own tries with a wait that doubles, the person's Try
// Now, and the menu bar's line. The reading itself (locked, fail closed) is tests/security/lock_client.sh's; the notice on the
// real LockClient is tests/shell/lock_client_down.
TestCase {
    name: "LockClientDown"

    function read(path) {
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl(path), false);
        xhr.send();
        return xhr.responseText;
    }

    // 15 s, 30 s, 1, 2, 4, 8 minutes, then every 10 minutes: never one try and then nothing.
    function test_theWaitDoublesUpToTheProbesLongest() {
        const waits = [Client.RESTART_FIRST_MS];
        for (let i = 0; i < 8; i++)
            waits.push(Client.nextRestartWait(waits[waits.length - 1]));
        compare(waits, [15000, 30000, 60000, 120000, 240000, 480000, 600000, 600000, 600000]);
        compare(Client.nextRestartWait(0), 30000);
        compare(Client.nextRestartWait(NaN), 30000);
        compare(Client.nextRestartWait(undefined), 30000);
        verify(Client.NOTICE_AFTER_MS < Client.RESTART_FIRST_MS, "the line is there before the first try");
    }

    // By itself the UI restarts the unit once per start of this UI, and only while nothing was ever published; every other try
    // is a start, which never kills a process that is only slow to publish (the review of ST-C05).
    function test_theUisOwnTryRestartsOnceAtMost() {
        compare(Client.restartCommand(false, false), ["systemctl", "--user", "--no-block", "restart", "grassfield-security.service"]);
        compare(Client.restartCommand(false, true), ["systemctl", "--user", "--no-block", "start", "grassfield-security.service"]);
        compare(Client.restartCommand(true, false), ["systemctl", "--user", "--no-block", "start", "grassfield-security.service"]);
        compare(Client.restartCommand(true, true)[3], "start");
        compare(Client.restartCommand(undefined, undefined)[3], "restart");
        for (const known of [true, false]) {
            for (const restarted of [true, false])
                verify(Client.restartCommand(known, restarted).join(" ").indexOf("reset-failed") < 0, "the start limit is the probe's and the person's");
        }
        // The wiring: the flag is given, set by the try itself and by Try Now, and nothing ever clears it.
        const client = read("../../shell/services/LockClient.qml");
        verify(/const command = Client\.restartCommand\(root\.everKnown, root\.restartedOnce\);\s+root\.restartedOnce = true;/.test(client));
        verify(/Quickshell\.execDetached\(Client\.tryNowCommand\(\)\);\s+root\.restartedOnce = true;/.test(client));
        compare(client.split("root.restartedOnce = ").length - 1, 2);
        verify(client.indexOf("restartedOnce = false") < 0);
        compare(client.split("property bool restartedOnce: false").length - 1, 1);
    }

    // Try Now is the probe's recovery, at once: the start limit reset, then the unit; nothing of it comes from outside.
    function test_tryNow() {
        const command = Client.tryNowCommand();
        compare(command.length, 5);
        compare(command.slice(0, 2), ["sh", "-c"]);
        compare(command[2], "systemctl --user reset-failed \"$1\"; exec systemctl --user --no-block restart \"$1\"");
        compare(command[4], "grassfield-security.service");
    }

    function test_wiring() {
        const client = read("../../shell/services/LockClient.qml");
        // Fail closed, as before: the reading takes no input from what is added.
        verify(client.indexOf("readonly property bool locked: LockState.uiLocked(root.known, root.stale, root.state, root.compositorLocked)") > 0);
        const added = client.slice(client.indexOf("// ---- a security process that publishes nothing ----"), client.indexOf("// ---- asking for a lock ----"));
        verify(added.length > 500);
        for (const write of ["root.stale =", "root.known =", "root.last =", "root.compositorLocked ="])
            verify(added.indexOf(write) < 0, "nothing there writes " + write);
        verify(added.indexOf("readonly property bool down: root.path !== \"\" && (!root.known || root.stale)") > 0);
        // Systemd is asked in a real session only, and Try Now only once the line is shown.
        verify(added.indexOf("readonly property bool canTryNow: Mode.session && root.downNoticed && !tryHold.running") > 0);
        verify(added.indexOf("if (!root.down || !Mode.session)") > 0);
        verify(added.indexOf("if (Mode.session)\n            restartTimer.start();") > 0);
        compare(added.split("Quickshell.execDetached(").length - 1, 2);
        verify(added.indexOf("Quickshell.execDetached(command);") > 0 && added.indexOf("Quickshell.execDetached(Client.tryNowCommand());") > 0);
        // The try comes again: the timer is started again after each one.
        verify(/Quickshell\.execDetached\(command\);\s+restartTimer\.start\(\);/.test(added));

        const bar = read("../../shell/menubar/MenuBar.qml");
        const item = bar.slice(bar.indexOf("id: securityButton"), bar.indexOf("// Screen Capture (Settings > Menu Bar"));
        verify(item.indexOf("visible: win.showSecurityDown") > 0);
        verify(/onActivated: \{\s+if \(win\.securityTryNow\)\s+LockClient\.tryNow\(\);/.test(item));
        verify(item.indexOf("qsTr(\"Security is restarting…\")") > 0 && item.indexOf("qsTr(\"Try Now\")") > 0);
        verify(item.indexOf("visible: win.securityTryNow") > 0);
        // Only while the session reads locked (a harness without the shell's wiring reads unlocked, and makes no LockClient).
        verify(bar.indexOf("readonly property bool showSecurityDown: SessionState.locked && LockClient.downNoticed") > 0);
        verify(bar.indexOf("readonly property bool securityTryNow: showSecurityDown && LockClient.canTryNow") > 0);
        // Never hidden by crowding, and counted in the room the status items take.
        verify(bar.indexOf("list.push({key: \"security\", width: securityButton.implicitWidth, optional: false});") > 0);
    }
}
