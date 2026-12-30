.pragma library

// What closing the lid does (LidChoice.qml). Pure, unit-tested by tests/unit/tst_lidlogic.qml.

// The inhibitor ended while it was wanted: tried again after this long.
var AGAIN_MS = 5000;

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
