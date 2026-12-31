.pragma library

// The UI's calls into the security process (ADR-0041 step 1, S2), pure (tests/security/tst_lockstate.qml). The UI holds no
// lock: the Grassfield menu, the screen corners and Search ask the security instance to lock, and the UI leases it the
// applications' org.freedesktop.ScreenSaver inhibitors, which the menu bridge serves to the UI, and says while a player plays
// (MPRIS). Each call is one `qs ipc`
// process against the security root by its path (the UI's own shellDir + "/security.qml": the packaged
// /usr/share/grassfield/shell/security.qml, or the dev tree's), with Quickshell's option variables cleared as every
// `qs ipc` caller of the session does (a stray QS_MANIFEST made `qs ipc -p` exit 108: the re-review of bf9e280), and bounded
// (a hung security process answers nothing within 5 s: the request is tried again, then handed to the stand-in).

// IPC target and function of each call (tests/security/ipc_inventory.sh reads this table as a real-session caller).
var IPC = {
    lock: ["lock", "lock"],
    changeUser: ["lock", "changeUser"],
    inhibit: ["idle", "inhibit"],
    playing: ["idle", "playing"]
};

// A lock request is retried this often (ms) for at most REQUEST_BUDGET_MS while the security process does not answer (it is
// restarting: systemd brings it back within about a second, then it loads).
var REQUEST_RETRY_MS = 250;
var REQUEST_BUDGET_MS = 10000;

// A state that does not parse is read once more after this long (LockClient.lookAgain): longer than a write over the file takes.
var LOOK_AGAIN_MS = 250;

// The security root next to the UI's root.
function securityRoot(shellDir) {
    var dir = String(shellDir || "");
    while (dir.length > 1 && dir.charAt(dir.length - 1) === "/")
        dir = dir.slice(0, -1);
    return dir === "" ? "" : dir + "/security.qml";
}

// The call a lock request makes: the Grassfield menu's "Change User…" locks too, then shows a login screen (ADR-0096, amendment 1).
function lockCall(reason) {
    return reason === "change-user" ? "changeUser" : "lock";
}

// argv of a call (`name` a key of IPC), or null without a root.
function command(name, root, args) {
    var target = IPC[name];
    if (!target || root === "")
        return null;
    var argv = ["env", "-u", "QS_CONFIG_PATH", "-u", "QS_CONFIG_NAME", "-u", "QS_MANIFEST", "timeout", "-k", "1", "5", "qs", "ipc", "-p", root, "call", target[0], target[1]];
    var extra = args || [];
    for (var i = 0; i < extra.length; i++)
        argv.push(String(extra[i]));
    return argv;
}

// `lock lock` (or `lock changeUser`, which answers the same) answered: the request is done (the lock decides; "refused: missing-pam" is its answer too). Anything else
// (nothing, "Not ready to accept queries yet", an error) is no answer: the request is tried again.
function lockAnswered(stdout) {
    var a = String(stdout || "").trim();
    return a === "ok" || a === "already-locked" || a.indexOf("refused:") === 0;
}

// The lease to ask for: INHIBIT_SECONDS while an application holds an inhibitor, Stay Awake is on (or a player plays), 0 (end it) otherwise. Renewed every

// INHIBIT_RENEW_MS (shell/security/idle/IdleModel.js holds the bound on the security side: 150 s).
var INHIBIT_SECONDS = 150;
var INHIBIT_RENEW_MS = 60000;

function inhibitSeconds(inhibited) {
    return inhibited === true ? INHIBIT_SECONDS : 0;
}

// ---- a security process that publishes nothing (stability audit of 2026-12-30, ST-L07 and ST-C05) ----
// While it publishes no fresh state the UI reads locked (fail closed) and refuses Apps, the Dock's keyboard and the menus.
// That stays as it is. What is added: the menu bar says it once it has lasted NOTICE_AFTER_MS (a security process that starts
// with the session, or comes back after a crash, publishes within a few seconds, which is not worth a line), the UI's own try is repeated, RESTART_FIRST_MS after the state went
// missing and then twice as long each time up to RESTART_MAX_MS (the probe's own longest delay), and the person has Try Now.
var NOTICE_AFTER_MS = 8000;
var RESTART_FIRST_MS = 15000;
var RESTART_MAX_MS = 600000;
// After Try Now the button is away for this long: the unit needs a few seconds to publish its first state.
var TRY_NOW_HOLD_MS = 10000;
var SECURITY_UNIT = "grassfield-security.service";

// The wait before the try after one that waited `ms`.
function nextRestartWait(ms) {
    var last = typeof ms === "number" && isFinite(ms) && ms >= RESTART_FIRST_MS ? ms : RESTART_FIRST_MS;
    return Math.min(last * 2, RESTART_MAX_MS);
}

// The UI's own try, by itself. A security process that has published nothing since this UI started is restarted ONCE (it is
// hung before its first state, or it is the process of an older build, which hosts no lock): exactly what the UI did before.
// Every other try is a start: `everKnown` (a state was read since this UI started) or `restarted` (this UI restarted the unit
// already, by itself or by Try Now). A start brings a stopped unit back and leaves one that still runs, slow or hung, to the
// probe, which waits longer before it kills (grassfield-shell-watchdog). A restart at every try killed, on a slow machine (a
// first start under load, software rendering), a healthy process that was about to publish, and with the probe's own
// restarts used up the unit's five starts in 300 s. Neither resets the unit's start limit: a unit that failed five times
// stays the probe's, and the person's (tryNowCommand).
function restartCommand(everKnown, restarted) {
    return ["systemctl", "--user", "--no-block", everKnown === true || restarted === true ? "start" : "restart", SECURITY_UNIT];
}

// Try Now, asked by the person: the unit's failed state and start limit are reset and it is restarted, as the probe's recovery
// does after its delay. The compositor keeps a lock that is held; the new process takes it back from its marker.
function tryNowCommand() {
    return ["sh", "-c", "systemctl --user reset-failed \"$1\"; exec systemctl --user --no-block restart \"$1\"", "sh", SECURITY_UNIT];
}
