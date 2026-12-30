.pragma library
.import "../lib/WirelessOutput.js" as Output
.import "../platform/MenuBridge.js" as Bridge

// A wireless display (docs/specs/wireless-display.md; ADR-0118): what the engine says, what it is asked, and the requests to Hyprland for the
// output of its own. Pure, unit-tested by tests/unit/tst_wirelessdisplay.qml; WirelessDisplay.qml runs the programs.
//
// The engine is cast-helper (protocol 9): one JSON object a line, both ways. What it says is checked here field by field: a receiver's name
// and model come from the network. The words for the person are the panel's: a code goes there, never the engine's own text.

const MAX_LINE = 262144;
// Characters a second it may say. It says the whole list again for each device it finds: two hundred found in one second are about that.
const MAX_RATE = 4194304;
// And lines a second.
const MAX_LINES = 2048;
const MAX_RECEIVERS = 32;
const MAX_NAME = 64;
const MAX_ID = 256;
const MAX_MISSING = 8;
const MARK = 4;
// Google's own that speak Google Cast and have no picture, by the model they announce: the engine does not say which has one.
const SOUND_ONLY = ["chromecast audio", "google cast group", "google home", "google home mini", "google nest mini", "nest audio", "nest wifi point"];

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

// A name that comes from the network, as it is shown: without the characters nobody sees, which could make two names look like one or turn a line round.
const UNSEEN = /[\u200b-\u200f\u202a-\u202e\u2060\u2066-\u2069\ufeff]/g;
function text(value, max) {
    return typeof value === "string" ? Bridge.plainText(value.replace(UNSEEN, ""), max) : "";
}

function idOf(value) {
    return typeof value === "string" && value !== "" && value.length <= MAX_ID && !/[\u0000-\u001f\u007f]/.test(value) ? value : "";
}

// A package's or a program's name ("gst-plugin-va"), "" for anything else.
function packageOf(value) {
    return typeof value === "string" && /^[A-Za-z0-9][A-Za-z0-9@._+-]{0,63}$/.test(value) ? value : "";
}

// What it said since the last time, cut in lines: {lines, rest (a line not ended yet), since, count and told (characters and lines in this second), over}. `heard` is the last answer, null at first;
// `over` once a line or a second holds more than an engine that works says: it is then stopped (WirelessDisplay.qml), and nothing of it is kept.
function take(heard, chunk, now) {
    const same = heard !== null && now - heard.since < 1000 && now >= heard.since;
    const count = (same ? heard.count : 0) + chunk.length;
    const over = {lines: [], rest: "", since: now, count: count, told: 0, over: true};
    if (count > MAX_RATE)
        return over;
    const lines = ((heard !== null ? heard.rest : "") + chunk).split("\n");
    const told = (same ? heard.told : 0) + lines.length - 1;
    if (told > MAX_LINES || lines.some(l => l.length > MAX_LINE))
        return over;
    return {lines: lines.slice(0, -1), rest: lines[lines.length - 1], since: same ? heard.since : now, count: count, told: told, over: false};
}

// The receivers that can show a display, [{id, name, model, cast, airplay, mark}], by name: Google Cast or AirPlay. The engine also finds loudspeakers
// and players of files (DLNA, Sonos): they are left out, those of Google Cast as far as their model says it. `mark` tells two that say the same of
// themselves apart: the end of the id each announces, which it chooses as it chooses its name; "" for the others.
function receivers(devices) {
    const out = [];
    for (const d of Array.isArray(devices) ? devices.slice(0, 256) : []) {
        if (d === null || typeof d !== "object")
            continue;
        const id = idOf(d.id), speaks = Array.isArray(d.protocols) ? d.protocols : [d.protocol];
        const model = text(d.model, MAX_NAME);
        const cast = speaks.indexOf("chromecast") >= 0 && SOUND_ONLY.indexOf(model.toLowerCase()) < 0, airplay = speaks.indexOf("airplay") >= 0;
        if (id === "" || !(cast || airplay) || out.some(r => r.id === id))
            continue;
        out.push({id: id, name: text(d.name, MAX_NAME) || model, model: model, cast: cast, airplay: airplay, mark: ""});
        if (out.length === MAX_RECEIVERS)
            break;
    }
    const looks = r => JSON.stringify([r.name.toLowerCase(), r.model.toLowerCase(), r.cast]);
    for (const r of out) {
        const alike = out.filter(o => looks(o) === looks(r)), end = o => o.id.replace(/[^A-Za-z0-9]/g, "").slice(-MARK).toUpperCase();
        if (alike.length > 1)
            r.mark = end(r) !== "" && alike.filter(o => end(o) === end(r)).length === 1 ? end(r) : String(alike.indexOf(r) + 1);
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

// What wireless-parts.sh said of a package: "present", "offered" (this computer can install it) or "none".
function partOf(said, name) {
    const m = String(said).split("\n").map(l => /^([a-z-]{1,32}) (present|offered|none)$/.exec(l)).find(m => m !== null && m[1] === name);
    return m ? m[2] : "none";
}

// ---- what the engine is asked ----

function discover(on) {
    return JSON.stringify({cmd: "discover", on: on === true});
}

function start(receiver) {
    const ask = {cmd: "start", device: receiver.id, protocol: receiver.cast ? "chromecast" : "airplay", audio: "tv", width: PICTURE.width, height: PICTURE.height, fps: PICTURE.fps};
    if (!receiver.cast)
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
