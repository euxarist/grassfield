.pragma library

// What closing the lid does (LidChoice.qml). Pure, unit-tested by tests/unit/tst_lidlogic.qml.

// The inhibitor ended while it was wanted: tried again after this long.
var AGAIN_MS = 5000;

// The choice for the power source in use: "sleep", "stay", or "auto", what logind does by itself. Without a battery there is no such setting
// (Settings shows Energy), so logind decides.
function choice(battery, onBattery, choiceOnBattery, choiceOnPower) {
    const own = onBattery === true ? choiceOnBattery : choiceOnPower;
    return battery === true && (own === "sleep" || own === "stay") ? own : "auto";
}
