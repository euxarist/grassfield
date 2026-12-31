.pragma library
.import "NotificationPrefs.js" as NotificationPrefs
.import "WallpaperConfig.js" as WallpaperConfig

// Profiles (cahier des charges R-6.18.1 to R-6.18.5; ADR-0115; docs/specs/profiles.md): a name that changes several things at once, and
// what starts it by itself. Pure, shared by the shell (services/Profiles.qml) and Settings: tests/unit/tst_profiles.qml.
//
// A profile of `profiles.list` is
//   {id, name, calm, apps, appearance, wallpaper, dock, awake, groups, set, hours: {on, days, from, until}, network, camera, meeting}
// `id` never changes; `name` is "" while a built-in one keeps its own word. What a profile does not touch is "leave" (or absent, or
// false): a new profile changes nothing.

var MAX = 12;
var MAX_NAME = 32;
var MAX_NETWORK = 32; // an SSID has at most 32 bytes (IEEE 802.11)
var BUILTIN = ["work", "development", "meeting", "personal"];
var DAY = 24 * 60;

var CHOICES = {
    calm: ["leave", "on", "off"],
    appearance: ["leave", "light", "dark", "auto"],
    groups: ["leave", "on", "off"],
    days: ["everyDay", "weekdays", "weekends"]
};
var SOURCES = ["builtin", "color", "file", "folder", "video"];
// Control characters, line separators and the bidirectional formatting characters: never part of a name.
var UNWANTED = /[\u0000-\u001f\u007f-\u009f\u061c\u200e\u200f\u2028\u2029\u202a-\u202e\u2066-\u2069]/;

function isObject(v) {
    return v !== null && typeof v === "object" && !Array.isArray(v);
}

function idOk(id) {
    return typeof id === "string" && (BUILTIN.indexOf(id) >= 0 || /^own-[1-9][0-9]{0,3}$/.test(id));
}

// One line of plain text of at most `max` characters, as it is kept.
function lineOk(text, max) {
    return typeof text === "string" && !UNWANTED.test(text) && text.trim() === text && [...text].length <= max;
}

function minuteOk(n) {
    return typeof n === "number" && Number.isInteger(n) && n >= 0 && n < DAY;
}

function blank(id, name) {
    return {id: id, name: name, calm: "leave", apps: [], appearance: "leave", wallpaper: null, dock: false, awake: false, groups: "leave", set: "",
        hours: {on: false, days: "weekdays", from: 540, until: 1080}, network: "", camera: false, meeting: false};
}

// A wallpaper as a profile keeps it: the source and the one value that source reads.
function wallpaperOf(raw) {
    if (!isObject(raw) || SOURCES.indexOf(raw.source) < 0)
        return null;
    if (raw.source === "builtin")
        return ["grassfield", "meadow", "rows", "ridgeline"].indexOf(raw.artwork) >= 0 ? {source: "builtin", artwork: raw.artwork} : null;
    if (raw.source === "color")
        return typeof raw.color === "string" && /^#[0-9a-fA-F]{6}$/.test(raw.color) ? {source: "color", color: raw.color.toLowerCase()} : null;
    return typeof raw.path === "string" && raw.path !== "" && WallpaperConfig.pathProblem(raw.path) === "" ? {source: raw.source, path: raw.path} : null;
}

// Why `raw` is not a profile as it is kept, "" when it is one.
function problemOf(raw) {
    if (!isObject(raw))
        return "expected objects";
    const known = Object.keys(blank("", ""));
    const strange = Object.keys(raw).find(k => known.indexOf(k) < 0);
    if (strange !== undefined)
        return "unknown field " + strange;
    if (!idOk(raw.id))
        return "bad id";
    if (!lineOk(raw.name, MAX_NAME) || (raw.name === "" && BUILTIN.indexOf(raw.id) < 0))
        return "a profile needs a name of one line";
    for (const key of ["calm", "appearance", "groups"]) {
        if (CHOICES[key].indexOf(raw[key]) < 0)
            return key + ": expected one of " + CHOICES[key].join(", ");
    }
    for (const key of ["dock", "awake", "camera", "meeting"]) {
        if (typeof raw[key] !== "boolean")
            return key + ": expected true or false";
    }
    if (raw.wallpaper !== null && JSON.stringify(wallpaperOf(raw.wallpaper)) !== JSON.stringify(raw.wallpaper))
        return "bad wallpaper";
    if (NotificationPrefs.problemNames(raw.apps) !== "")
        return "apps: " + NotificationPrefs.problemNames(raw.apps);
    if (raw.set !== "" && !/^set-[1-9][0-9]{0,3}$/.test(raw.set))
        return "bad set";
    if (!lineOk(raw.network, MAX_NETWORK))
        return "bad network";
    const h = raw.hours;
    if (!isObject(h) || typeof h.on !== "boolean" || CHOICES.days.indexOf(h.days) < 0 || !minuteOk(h.from) || !minuteOk(h.until) || Object.keys(h).length !== 4)
        return "bad hours";
    return "";
}

// Why a list cannot be written, "" when it can.
function problem(list) {
    if (!Array.isArray(list) || list.length > MAX)
        return "expected at most " + MAX + " profiles";
    for (let i = 0; i < list.length; i++) {
        const why = problemOf(list[i]);
        if (why !== "")
            return why;
        if (list.some((p, j) => j < i && p.id === list[i].id))
            return "an id is there twice";
    }
    return "";
}

// The list a reader uses: each entry completed with what it does not say, the bad and repeated ones left out.
function normalize(list) {
    const out = [];
    for (const raw of Array.isArray(list) ? list : []) {
        if (!isObject(raw) || out.length >= MAX)
            continue;
        const p = blank(raw.id, "");
        for (const key of Object.keys(p)) {
            if (raw[key] === undefined || key === "id")
                continue;
            const next = Object.assign({}, p);
            next[key] = key === "hours" && isObject(raw.hours) ? Object.assign({}, p.hours, raw.hours) : key === "wallpaper" ? wallpaperOf(raw.wallpaper) : raw[key];
            // A field that does not read keeps the profile, without it.
            if (problemOf(Object.assign({}, next, {name: next.name === "" ? "x" : next.name})) === "")
                p[key] = next[key];
        }
        if (problemOf(p) === "" && !out.some(o => o.id === p.id))
            out.push(p);
    }
    return out;
}

// The word and the symbol of a profile. One the person made, or renamed, has its own word.
function nameOf(p) {
    if (p === null)
        return "";
    if (p.name !== "")
        return p.name;
    return {
        work: qsTranslate("Profiles", "Work"),
        development: qsTranslate("Profiles", "Development"),
        meeting: qsTranslate("Profiles", "Meeting"),
        personal: qsTranslate("Profiles", "Personal", "the profile for one's own life, beside Work")
    }[p.id] ?? "";
}

function symbolOf(p) {
    return p === null ? "profile" : {work: "briefcase", development: "code", meeting: "meeting", personal: "sprout"}[p.id] ?? "profile";
}

function find(list, id) {
    return list.find(p => p.id === id) ?? null;
}

// `list` with the profile `id` changed by `changes`; the same list when that is not a profile that can be kept.
function changed(list, id, changes) {
    const next = list.map(p => p.id === id ? Object.assign({}, p, changes, {id: id}) : p);
    return problem(next) === "" ? next : list;
}

// A new one at the end, or the same list when there is no room or no name.
function added(list, name) {
    const used = list.map(p => /^own-/.test(p.id) ? Number(p.id.slice(4)) : 0);
    const next = list.concat([blank("own-" + (Math.max(0, ...used) + 1), name)]);
    return problem(next) === "" ? next : list;
}

// The four of Grassfield that are missing, as `defaults` has them, back at the end.
function withBuiltin(list, defaults) {
    const next = list.concat(defaults.filter(p => BUILTIN.indexOf(p.id) >= 0 && find(list, p.id) === null));
    return problem(next) === "" ? next : list;
}

function removed(list, id) {
    return list.filter(p => p.id !== id);
}

// ---- What starts one by itself ----

function dayOk(days, weekday) {
    const weekend = weekday === 0 || weekday === 6;
    return days === "everyDay" || (days === "weekends") === weekend;
}

// Whether `now` is in the hours, on a day they start on. An end at or before the start is on the next day.
function inHours(hours, now) {
    if (!hours.on)
        return false;
    const minute = now.getHours() * 60 + now.getMinutes();
    const today = now.getDay();
    if (hours.from < hours.until)
        return minute >= hours.from && minute < hours.until && dayOk(hours.days, today);
    return (minute >= hours.from && dayOk(hours.days, today)) || (minute < hours.until && dayOk(hours.days, (today + 6) % 7));
}

// The profile that wants to be on, "" for none. `facts`: {now: Date, network, camera, meeting}. What happens now (a camera, a meeting)
// comes before where one is (the network), and that before the hour; then the order of the list.
function wanted(list, facts) {
    const now = list.find(p => (p.camera && facts.camera === true) || (p.meeting && facts.meeting === true));
    const place = list.find(p => p.network !== "" && p.network === facts.network);
    const hour = list.find(p => inHours(p.hours, facts.now));
    return (now ?? place ?? hour ?? {id: ""}).id;
}

// Whether a profile of the list waits for this: "network", "camera", "meeting" or "hours".
function waitsFor(list, what) {
    return list.some(p => what === "network" ? p.network !== "" : what === "hours" ? p.hours.on : p[what] === true);
}

// ---- Which one is on ----

// `choice` is {manual, auto, dismissed}: the one the person chose, the one that started by itself, and whether the person said no to that
// one while it lasts.
function active(choice) {
    return choice.auto !== "" && !choice.dismissed ? choice.auto : choice.manual;
}

// What wants to be on changed. The person's no was to the one before.
function withAuto(choice, auto) {
    return auto === choice.auto ? choice : {manual: choice.manual, auto: auto, dismissed: false};
}

// The person chose `id` ("" for none). While one started by itself is on, another choice holds until that one would have ended.
function withPick(choice, id) {
    if (choice.auto === "")
        return {manual: id, auto: "", dismissed: false};
    if (id === choice.auto)
        return {manual: choice.manual, auto: choice.auto, dismissed: false};
    return {manual: id, auto: choice.auto, dismissed: true};
}

// A profile that is no longer in the list is not on.
function pruned(choice, list) {
    const keep = id => id !== "" && find(list, id) !== null ? id : "";
    return {manual: keep(choice.manual), auto: keep(choice.auto), dismissed: choice.dismissed === true && keep(choice.auto) !== ""};
}

// ---- What it changes, and what comes back ----

// {key: value} of what `profile` sets: "calm" and "groups" true or false, "appearance", "wallpaper" ({source, artwork, color, path}, what the
// profile does not say as it is), "awake" (true alone), "dock" (the apps of its own Dock, or those there are now the first time).
function settles(profile, docks, now) {
    const out = {};
    if (profile === null)
        return out;
    if (profile.calm !== "leave")
        out.calm = profile.calm === "on";
    if (profile.groups !== "leave")
        out.groups = profile.groups === "on";
    if (profile.appearance !== "leave")
        out.appearance = profile.appearance;
    if (profile.wallpaper !== null)
        out.wallpaper = Object.assign({}, now.wallpaper, profile.wallpaper);
    if (profile.awake)
        out.awake = true;
    if (profile.dock)
        out.dock = docks[profile.id] ?? now.dock;
    return out;
}

function same(a, b) {
    return JSON.stringify(a) === JSON.stringify(b);
}

// From the profile that is on to `profile` (null for none): {set: {key: value to set}, held: {key: {before, set}}, docks}. `held` is what the
// profile that ends had set and what was there before it; `now` the values as they are. What the person changed meanwhile stays, and is
// what comes back later; the Dock is the exception: what changed in it belongs to the profile that ends (`from`).
function turned(from, profile, held, docks, now) {
    const nextDocks = Object.assign({}, docks);
    if (held.dock !== undefined && from !== "")
        nextDocks[from] = now.dock;
    const wants = settles(profile, nextDocks, held.dock !== undefined ? Object.assign({}, now, {dock: held.dock.before}) : now);
    const set = {};
    const nextHeld = {};
    const keys = Object.keys(held).concat(Object.keys(wants).filter(k => held[k] === undefined));
    for (const key of keys) {
        const mine = held[key];
        const before = mine === undefined || (key !== "dock" && !same(now[key], mine.set)) ? now[key] : mine.before;
        if (wants[key] !== undefined) {
            nextHeld[key] = {before: before, set: wants[key]};
            if (!same(now[key], wants[key]))
                set[key] = wants[key];
        } else if (!same(now[key], before)) {
            set[key] = before;
        }
    }
    return {set: set, held: nextHeld, docks: nextDocks};
}

// ---- What is kept between two runs ----

// The kept state as {choice, applied, held, docks}, null for anything that is not one. A profile that is gone keeps no Dock; what it changed
// still comes back.
function stored(text, list) {
    let j;
    try {
        j = JSON.parse(String(text));
    } catch (e) {
        return null;
    }
    if (!isObject(j) || j.v !== 1 || !isObject(j.choice) || !isObject(j.held) || !isObject(j.docks) || typeof j.applied !== "string")
        return null;
    const id = v => typeof v === "string" ? v : "";
    const held = {};
    const fits = {
        calm: v => typeof v === "boolean",
        groups: v => typeof v === "boolean",
        awake: v => typeof v === "boolean",
        appearance: v => ["light", "dark", "auto"].indexOf(v) >= 0,
        wallpaper: v => isObject(v) && ["source", "artwork", "color", "path"].every(k => typeof v[k] === "string"),
        dock: v => Array.isArray(v) && v.every(a => typeof a === "string")
    };
    for (const key of Object.keys(fits)) {
        const h = j.held[key];
        if (isObject(h) && fits[key](h.before) && fits[key](h.set))
            held[key] = {before: h.before, set: h.set};
    }
    const docks = {};
    for (const p of list) {
        if (fits.dock(j.docks[p.id]))
            docks[p.id] = j.docks[p.id];
    }
    return {choice: {manual: id(j.choice.manual), auto: id(j.choice.auto), dismissed: j.choice.dismissed === true}, applied: j.applied, held: held, docks: docks};
}
