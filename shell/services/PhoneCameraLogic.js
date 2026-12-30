.pragma library

// The phone as a camera or a scanner, the shell's side (docs/specs/phone-camera.md; ADR-0119): what grassfield-phone-camera says, line by
// line, as the state the panel and In Progress read. Pure functions, unit-tested by tests/unit/tst_phonecamera.qml.

const USES = ["camera", "documents"];
const PHONES = ["iphone", "ipad", "android", "other"];
const LIVE = ["live", "paused", "none", "stopped"];
// Why it ended: the person's end, the times of the program (apps/phone-camera/src/bounds.h), what this computer lacks, or anything else ("broken").
const ENDS = ["left", "stopped", "late", "silent", "long", "network", "port", "certificate", "sandbox", "downloads", "broken"];
const FILES = 60;

// `phase`: "" (off), "starting", "closed" (the firewall), "waiting", "joined", "ended".
function off() {
    return {phase: "", use: "", codes: [], at: 0, port: 0, camera: "", setup: "", phone: "", live: "", shown: "", everywhere: false, pages: 0, files: [], why: ""};
}

function begun(use) {
    return Object.assign(off(), {phase: "starting", use: USES.indexOf(use) >= 0 ? use : "camera"});
}

function text(value, most) {
    return typeof value === "string" ? value.replace(/[\u0000-\u001f\u007f-\u009f\u200e\u200f\u202a-\u202e\u2066-\u2069]/g, " ").slice(0, most) : "";
}

// A code of the program: {address, wireless, fingerprint (of the certificate shown at that address), code ({size, rows} for QrCode, null without qrencode)}; null for what is not one.
function codeOf(o) {
    if (o === null || typeof o !== "object" || !/^https:\/\/[0-9.]{7,15}:[0-9]{4,5}\/[A-Za-z0-9_-]{32}$/.test(o.address))
        return null;
    const rows = Array.isArray(o.rows) ? o.rows : [];
    const size = rows.length;
    const whole = size >= 29 && size <= 185 && rows.every(r => typeof r === "string" && r.length === size && /^[01]+$/.test(r));
    return {address: o.address, wireless: o.wireless === true, fingerprint: text(o.fingerprint, 32), code: whole ? {size: size, rows: rows} : null};
}

// The state after `line`; the same one for a line that is none of ours.
function after(state, line) {
    let o = null;
    try {
        o = JSON.parse(line);
    } catch (e) {
        return state;
    }
    if (o === null || typeof o !== "object" || state.phase === "" || state.phase === "ended")
        return state;
    const set = change => Object.assign({}, state, change);
    switch (o.state) {
    case "waiting": {
        const codes = (Array.isArray(o.codes) ? o.codes : []).slice(0, 4).map(codeOf).filter(c => c !== null);
        return codes.length === 0 ? state : set({phase: "waiting", codes: codes, at: 0, port: Number.isInteger(o.port) ? o.port : 0,
            camera: text(o.camera, 64), setup: text(o.setup, 200)});
    }
    case "joined":
        // The code has done its work: nothing keeps it.
        return set({phase: "joined", codes: [], at: 0, phone: PHONES.indexOf(o.phone) >= 0 ? o.phone : "other"});
    case "camera":
        return LIVE.indexOf(o.camera) < 0 ? state : set({use: o.camera === "stopped" ? state.use : "camera", live: o.camera === "stopped" ? "" : o.camera, shown: text(o.name, 64),
            everywhere: o.everywhere === true});
    case "pages":
        return Number.isInteger(o.pages) && o.pages >= 0 ? set({use: "documents", pages: Math.min(o.pages, FILES)}) : state;
    case "written": {
        const files = (Array.isArray(o.files) ? o.files : []).filter(f => typeof f === "string" && f.startsWith("/")).slice(0, FILES);
        return files.length > 0 ? set({files: files}) : state;
    }
    case "ended":
        return over(state, o.why);
    }
    return state;
}

function over(state, why) {
    return Object.assign(off(), {phase: "ended", use: state.use, phone: state.phone, files: state.files, setup: state.setup, live: state.live, why: ENDS.indexOf(why) >= 0 ? why : "broken"});
}

// Whether the end is worth a word when the panel is not there to say it: the apps were watching this camera, and nobody stopped it.
function lost(before, now) {
    return now.phase === "ended" && before.phase === "joined" && (before.live === "live" || before.live === "paused") && ["left", "stopped"].indexOf(now.why) < 0;
}

// Whether the phone can reach this computer: "open", "closed" (Omarchy's firewall keeps it out), "other" (a firewall that Grassfield does not
// read runs). `answer`: grassfield-connect-set's ("on open"), which looks at the rules only when Connect's engine is installed; `ufw`: the
// text of /etc/ufw/ufw.conf.
function firewall(answer, ufw) {
    const way = String(answer || "").trim().split(/\s+/)[1] || "";
    if (way === "closed" || way === "other" || way === "open")
        return way;
    return way !== "none" && /^\s*ENABLED\s*=\s*yes\s*$/m.test(ufw || "") ? "closed" : "open";
}

// The devices of Connect whose browser can be given the page: phones and tablets that are here and may have files.
function takers(devices) {
    return devices.filter(d => d.reachable && d.can.indexOf("files") >= 0 && ["phone", "tablet"].indexOf(d.kind) >= 0).slice(0, 2);
}

function hostOf(address) {
    const m = /^https:\/\/([0-9.]+):/.exec(address);
    return m === null ? "" : m[1];
}

function folderOf(path) {
    return path.slice(0, Math.max(1, path.lastIndexOf("/")));
}

function nameOf(path) {
    return path.slice(path.lastIndexOf("/") + 1);
}
