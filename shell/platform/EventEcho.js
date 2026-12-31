.pragma library

// The echo that tells whether Hyprland's event socket still reaches the shell (stability audit of 2026-12-30, ST-C01).
// Hyprland drops a subscriber of its event socket whose queue overflows, and Quickshell 0.3.2 offers neither a sign of it nor
// a way to connect again (its Hyprland object has no signal and no method for the event socket): windows, desktops, the
// focus and the keys bindings.lua sends as events all stop, while the process draws and beats as before.
//
// Every EVERY_MS the shell asks Hyprland, on the request socket, for one event of Hyprland's own `event` dispatcher (no
// extension needed: the session without it has the same check), `custom>>gfecho/1 <instance>.<n>`. Hyprland writes the event
// before it answers the request, so once the answer is "ok" the event is already on its way. A miss is counted only when:
//   - Hyprland answered "ok" (a compositor that is slow, busy or gone answers late or not at all: no verdict, and no second
//     echo is sent while one is out);
//   - GRACE_MS later no event of any kind was read since the echo was sent;
//   - this process has read one of its own echoes before (`proved`): a Hyprland whose answer is "ok" without the event is
//     never taken for a lost stream.
// Any event read clears the count. LOST_AFTER misses in a row: the stream is lost, and in a session the shell exits with
// EXIT_CODE so that systemd starts it again with a new connection (the loop detector counts it as any other failure).

var EVERY_MS = 30000;
var GRACE_MS = 10000;
// How long Hyprland may take to answer one echo request: under load its request socket has taken seconds.
var ANSWER_MS = 20000;
var LOST_AFTER = 2;
// EX_TEMPFAIL: neither 0 (a clean end) nor 255 (Quickshell's own: the compositor went away, or no configuration).
var EXIT_CODE = 75;

var PREFIX = "gfecho/1 ";

// The payload of echo `n` of the process `instance` (digits only, both).
function payload(instance, n) {
    return PREFIX + Math.floor(instance) + "." + Math.floor(n);
}

// The request-socket line that makes Hyprland emit `custom>>payload`: the Lua dispatcher, or the classic one.
function line(instance, n, usingLua) {
    const text = payload(instance, n);
    return usingLua ? "dispatch hl.dsp.event(\"" + text + "\")" : "dispatch event " + text;
}

// Whether a `custom` event's data is an echo of this process (any of them: a late one proves the stream as well).
function ours(data, instance) {
    const text = String(data);
    if (text.indexOf(PREFIX) !== 0)
        return false;
    const m = /^(\d+)\.(\d+)$/.exec(text.slice(PREFIX.length));
    return !!m && m[1] === String(Math.floor(instance));
}

// Hyprland's answer to the echo request: "ok" (the event was emitted), "rejected" (an error answer: this Hyprland has no
// such dispatcher, the check stops) or "none" (no answer, a timeout, anything else: no verdict).
function answer(reply, ok) {
    if (!ok || typeof reply !== "string")
        return "none";
    const text = reply.trim();
    if (text === "ok")
        return "ok";
    return /^error\b/i.test(text) || /\b(invalid|unknown|no such)\b/i.test(text) ? "rejected" : "none";
}

// Whether an answer stops the check for good: an error answer to an echo sent in the syntax Hyprland takes now (`sentLua`
// is the syntax it left in, `usingLua` the one known when the answer came). The syntax is known only once Hyprland has answered
// Quickshell's `status` request: an echo that left before, in the other syntax, was refused for that alone.
function refusal(answer, sentLua, usingLua) {
    return answer === "rejected" && !!sentLua === !!usingLua;
}

// The verdict GRACE_MS after an "ok": {misses, lost}. `heard`: an event was read since the echo was sent; `proved`: an echo
// of this process was read before; `misses`: the count so far.
function verdict(heard, proved, misses) {
    if (heard)
        return {misses: 0, lost: false};
    if (!proved)
        return {misses: 0, lost: false};
    const next = misses + 1;
    return {misses: next, lost: next >= LOST_AFTER};
}
