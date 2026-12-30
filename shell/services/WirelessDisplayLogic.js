.pragma library
.import "../lib/WirelessOutput.js" as Output
.import "../platform/MenuBridge.js" as Bridge

// A wireless display (docs/specs/wireless-display.md; ADR-0118): what the engine says, what it is asked, and the requests to Hyprland for the
// output of its own. Pure, unit-tested by tests/unit/tst_wirelessdisplay.qml; WirelessDisplay.qml runs the programs.
//
// The engine is cast-helper (protocol 9): one JSON object a line, both ways. What it says is checked here field by field: a receiver's name
// and model come from the network. The words for the person are the panel's: a code goes there, never the engine's own text.

const MAX_LINE = 262144;
const MAX_RECEIVERS = 32;
const MAX_NAME = 64;
const MAX_ID = 256;
const MAX_MISSING = 8;

// The picture asked for: what every television of the last ten years takes. The engine makes it smaller for a display of another shape.
const PICTURE = {width: 1920, height: 1080, fps: 30};
// The ports the engine may use when the receiver speaks AirPlay (some receivers call back; docs/specs/wireless-display.md section 6).
const AIRPLAY_PORTS = "47840-47849";

// The engine's words for the parts of a connection -> the shell's; anything else reads as the first.
const PHASES = {starting: "starting", authorizing: "starting", pairing: "pairing", casting: "on"};

// The engine's codes -> why it did not work, as the panel says it ("failed" for every other one).
const REASONS = {
    airplayFailed: "refused",
    authorizationTimeout: "unanswered",
    avahi: "discovery",
    busy: "busy",
    deviceLost: "lost",
    deviceNotFound: "lost",
    encoderMissing: "missing",
    launchRefused: "refused",
    missingDependency: "missing",
    portalDenied: "share",
    receiverStopped: "ended"
};

function text(value, max) {
    return Bridge.plainText(value, max);
}

function idOf(value) {
    return typeof value === "string" && value !== "" && value.length <= MAX_ID && !/[\u0000-\u001f\u007f]/.test(value) ? value : "";
}

// A package's or a program's name ("gst-plugin-va"), "" for anything else.
function packageOf(value) {
    return typeof value === "string" && /^[A-Za-z0-9][A-Za-z0-9@._+-]{0,63}$/.test(value) ? value : "";
}

// The receivers that can show a display, [{id, name, model, cast, airplay}], by name: Google Cast or AirPlay. The engine also finds loudspeakers
// and players of files (DLNA, Sonos): they are left out.
function receivers(devices) {
    const out = [];
    for (const d of Array.isArray(devices) ? devices.slice(0, 256) : []) {
        if (d === null || typeof d !== "object")
            continue;
        const id = idOf(d.id), speaks = Array.isArray(d.protocols) ? d.protocols : [d.protocol];
        const cast = speaks.indexOf("chromecast") >= 0, airplay = speaks.indexOf("airplay") >= 0;
        if (id === "" || !(cast || airplay) || out.some(r => r.id === id))
            continue;
        const model = text(d.model, MAX_NAME);
        out.push({id: id, name: text(d.name, MAX_NAME) || model, model: model, cast: cast, airplay: airplay});
        if (out.length === MAX_RECEIVERS)
            break;
    }
    return out.sort((a, b) => a.name.localeCompare(b.name) || (a.id < b.id ? -1 : 1));
}

// One line of the engine: {event: "state", receivers, session: {phase, credential} or null}, {event: "error", reason, missing, search (the search's
// own failure, not the connection's)}, {event: "warning", code}, or null for what says nothing here.
function read(line) {
    if (typeof line !== "string" || line.length > MAX_LINE)
        return null;
    let m;
    try {
        m = JSON.parse(line);
    } catch (e) {
        return null;
    }
    if (m === null || typeof m !== "object")
        return null;
    if (m.event === "state") {
        const s = m.session !== null && typeof m.session === "object" ? m.session : null;
        return {
            event: "state",
            receivers: receivers(m.devices),
            session: s === null ? null : {
                phase: Object.prototype.hasOwnProperty.call(PHASES, s.phase) ? PHASES[s.phase] : "starting",
                credential: s.credential === "password" ? "password" : "pin"
            }
        };
    }
    if (m.event === "error") {
        const missing = (Array.isArray(m.missing) ? m.missing : []).map(packageOf).filter(p => p !== "").slice(0, MAX_MISSING);
        const search = m.feature === "discovery" || m.code === "avahi";
        return {event: "error", search: search, missing: missing,
            reason: search ? "discovery" : Object.prototype.hasOwnProperty.call(REASONS, m.code) ? REASONS[m.code] : "failed"};
    }
    if (m.event === "warning")
        return {event: "warning", code: m.code === "airplaySound" || m.code === "soundOnBoth" ? m.code : ""};
    return null;
}

// ---- what the engine is asked ----

function discover(on) {
    return JSON.stringify({cmd: "discover", on: on === true});
}

function start(receiver) {
    const ask = {cmd: "start", device: receiver.id, audio: "tv", width: PICTURE.width, height: PICTURE.height, fps: PICTURE.fps};
    if (receiver.airplay)
        ask.airplayPorts = AIRPLAY_PORTS;
    return JSON.stringify(ask);
}

function pair(code) {
    return JSON.stringify({cmd: "pair", pin: code});
}

function stop() {
    return JSON.stringify({cmd: "stop"});
}

// What the person may type for a receiver that asks for the code on its screen, or a password of its own.
function isCode(code) {
    return typeof code === "string" && code.trim() !== "" && code.length <= 64 && !/[\u0000-\u001f\u007f]/.test(code);
}

// ---- the output of its own ----

// Hyprland's requests, as hyprctl sends them. The rule comes first: the output is then born with its size, at the right of the others.
function ruleRequest() {
    return "/eval hl.monitor({ output = \"" + Output.NAME + "\", mode = \"" + PICTURE.width + "x" + PICTURE.height + "@60\", position = \"auto-right\", scale = 1 })";
}

function createRequest() {
    return "/output create headless " + Output.NAME;
}

function removeRequest() {
    return "/output remove " + Output.NAME;
}

// The output the picture is taken from, "" when there is none to take: the one of its own, or the display the person looks at.
function sourceOf(mode, looked, names) {
    const name = mode === "extend" ? Output.NAME : looked;
    return (Array.isArray(names) ? names : []).indexOf(name) >= 0 ? name : "";
}

// The row the keys are on after a list that changed: the receiver they were on if it is there, else the same place, else the last one; -1 for none.
function rowOf(list, id, before) {
    const at = list.findIndex(r => r.id === id);
    return at >= 0 ? at : Math.min(Math.max(before, 0), list.length - 1);
}
