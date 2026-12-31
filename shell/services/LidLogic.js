.pragma library

// What closing the lid does (LidChoice.qml). Pure, unit-tested by tests/unit/tst_lidlogic.qml.

// The inhibitor ended while it was wanted: tried again after this long.
var AGAIN_MS = 5000;

// Whether logind's lock on the lid is wanted. "Stay on" for the source in use; and, on the power adapter, already for a battery that says "stay"
// while logind leaves the computer on there by itself (`rule`: what it does on the adapter): the adapter unplugged under a closed lid, logind
// looks at the lid at once, and a lock taken then would come after its sleep. It changes nothing meanwhile.
function holds(battery, onBattery, choiceOnBattery, choiceOnPower, rule) {
    const now = choice(battery, onBattery, choiceOnBattery, choiceOnPower);
    if (now !== "auto")
        return now === "stay";
    return battery === true && onBattery !== true && choiceOnBattery === "stay" && (rule === "ignore" || rule === "lock");
}

// What logind does on the power adapter, from busctl's two lines (HandleLidSwitchExternalPower, empty when HandleLidSwitch decides; HandleLidSwitch).
function ruleOnPower(text) {
    const values = String(text).split("\n").map(line => /^s "([a-z-]*)"$/.exec(line.trim())).filter(found => found !== null).map(found => found[1]);
    return values.length === 2 ? values[0] || values[1] : "";
}

// A line of `gdbus monitor` on logind's seat after which the session on the screen may be another one: the monitor listens now, or the seat
// says that it changed.
function seatMoved(line) {
    return typeof line === "string" && (line.indexOf("The name org.freedesktop.login1 is owned by ") === 0 || line.indexOf("'ActiveSession'") >= 0);
}

// The choice for the power source in use: "sleep", "stay", or "auto", what logind does by itself. Without a battery there is no such setting
// (Settings shows Energy), so logind decides.
function choice(battery, onBattery, choiceOnBattery, choiceOnPower) {
    const own = onBattery === true ? choiceOnBattery : choiceOnPower;
    return battery === true && (own === "sleep" || own === "stay") ? own : "auto";
}
