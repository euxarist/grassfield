.pragma library
.import "Steps.js" as Steps
.import "../notifications/CountdownsLogic.js" as Hours

// When a kept command runs by itself (ADR-0113 D-9, docs/specs/keep.md section 4). Pure: no clock, no display; ByItself.qml keeps the time and runs. A command has one
// trigger or none:
//   {at: "08:30", days: [1, 2, 3, 4, 5]}   a time of the day and its days (0 is Sunday), each once, in order;
//   {display: "connected" | "removed"}     a display that comes, or goes.

const DISPLAYS = ["connected", "removed"];
// Later than this after its minute, a time has passed: it is not made up for (the computer slept, the session was locked).
const LATE_MS = 60000;

function valid(when) {
    if (when === null || typeof when !== "object" || Array.isArray(when))
        return false;
    const keys = Object.keys(when).sort().join();
    if (keys === "display")
        return DISPLAYS.indexOf(when.display) >= 0;
    if (keys !== "at,days" || typeof when.at !== "string" || !/^([01]\d|2[0-3]):[0-5]\d$/.test(when.at) || !Array.isArray(when.days))
        return false;
    return when.days.length > 0 && when.days.every((d, i) => Number.isInteger(d) && d >= 0 && d <= 6 && (i === 0 || d > when.days[i - 1]));
}

// Whether a list may run without the person: it opens things, or sets what Undo puts back. Not the window in front, which nobody chose at that moment, nor another track.
function allowed(steps) {
    return steps.every(s => s.front !== true && (Steps.undoable(s) || ["open", "settings", "folder"].indexOf(s.action) >= 0));
}

// ---- what is typed --------------------------------------------------------------------------------------------------------------

const DAYS = Hours.WEEKDAYS.map(names => names.split("|").map(n => n + "s?").join("|"));
const ALL = [0, 1, 2, 3, 4, 5, 6];
const GROUPS = [
    [/^(?:(?:every|each) +day|everyday|daily|tous +les +jours|chaque +jour)(?![a-z])/, ALL],
    [/^(?:(?:every|each) +morning|tous +les +matins|chaque +matin)(?![a-z])/, ALL],
    [/^(?:(?:every|each) +(?:evening|night)|tous +les +soirs|chaque +soir)(?![a-z])/, ALL],
    [/^(?:on +|every +)?(?:weekdays?|working +days?|week +days?)(?![a-z])/, [1, 2, 3, 4, 5]],
    [/^(?:en +semaine|(?:les +)?jours +(?:de +semaine|ouvres|ouvrables))(?![a-z])/, [1, 2, 3, 4, 5]],
    [/^(?:(?:on|at) +(?:the +)?|every +)?week-?ends?(?![a-z])/, [0, 6]],
    [/^(?:(?:le|les|chaque) +)?week-?ends?(?![a-z])/, [0, 6]]
];
const JOIN = /^(?:[ ,;.]+|(?:and|et|on|the|every|each|le|les|du|de|chaque|tous)(?![a-z]))+/;
const TO = /^ *(?:[-–]|(?:to|through|au|a|jusqu'au)(?![a-z])) *(?:le +)?/;

function _day(f) {
    for (let i = 0; i < 7; i++) {
        const m = new RegExp("^(?:" + DAYS[i] + ")(?![a-z])").exec(f);
        if (m)
            return {day: i, length: m[0].length};
    }
    return null;
}

// Every word must be understood: "Monday to Friday at 8:30", "le lundi et le jeudi à 9 h", "every evening at 9", "8:30", "display connected", "quand un écran est débranché".
// `hours12`: the session says its hours twice a day. Null when the text is not all of it a time or a display.
function read(text, hours12) {
    let f = Hours.fold(text).trim().replace(/[,;]( |$)/g, " ").replace(/ +/g, " ").replace(/\.$/, "");
    const display = _display(f);
    if (display !== null)
        return display;
    const days = {};
    let hour = null;
    let evening = false;
    while (f !== "") {
        const group = GROUPS.find(g => g[0].test(f));
        if (group !== undefined) {
            const said = group[0].exec(f)[0];
            evening = evening || /evening|night|soir/.test(said);
            for (const d of group[1])
                days[d] = true;
            f = f.slice(said.length);
            continue;
        }
        // "Every day" is a group, "every Monday" a day after a small word.
        const skip = JOIN.exec(f);
        if (skip) {
            f = f.slice(skip[0].length);
            continue;
        }
        const first = _day(f);
        if (first !== null) {
            f = f.slice(first.length);
            const to = TO.exec(f);
            const last = to !== null ? _day(f.slice(to[0].length)) : null;
            for (let d = first.day; ; d = (d + 1) % 7) {
                days[d] = true;
                if (last === null || d === last.day)
                    break;
            }
            if (last !== null)
                f = f.slice(to[0].length + last.length);
            continue;
        }
        const at = /^(?:at|a|vers|by) +/.exec(f);
        const rest = at !== null ? f.slice(at[0].length) : f;
        const h = hour === null ? Hours.readHour(rest, at !== null, hours12) : null;
        if (h === null)
            return null;
        hour = h;
        f = rest.slice(h.length);
    }
    if (hour === null)
        return null;
    const h = evening && hour.h < 12 && hour.h > 0 ? hour.h + 12 : hour.h;
    const list = ALL.filter(d => days[d] === true);
    const two = n => String(n).padStart(2, "0");
    return {at: two(h) + ":" + two(hour.min), days: list.length > 0 ? list : ALL.slice()};
}

function _display(f) {
    const m = /^(?:(?:when|quand|lorsque|lorsqu'|des qu') *)?(?:(?:a|an|the|my|un|l'|le|mon) *)?(?:external +)?(?:display|screen|monitor|ecran|moniteur)(?: +externe)? +(?:(?:is|gets|est) +)?([a-z]+)$/.exec(f);
    if (m === null)
        return null;
    if (/^(?:connected|plugged|branche|connecte)$/.test(m[1]))
        return {display: "connected"};
    return /^(?:disconnected|unplugged|removed|debranche|deconnecte|retire)$/.test(m[1]) ? {display: "removed"} : null;
}

// ---- the time -------------------------------------------------------------------------------------------------------------------

// The minute (ms) of `when` in the day of `now`, null on a day that is not one of its own.
function _today(when, now) {
    const d = new Date(now);
    if (when.days.indexOf(d.getDay()) < 0)
        return null;
    const [h, min] = when.at.split(":").map(Number);
    const at = new Date(d.getFullYear(), d.getMonth(), d.getDate(), h, min, 0, 0);
    // An hour that this day does not have (the clocks change) is not another one.
    return at.getHours() === h && at.getMinutes() === min ? at.getTime() : null;
}

// The minute that has come since `last` (ms), null for none. One that came more than LATE_MS ago has passed.
function due(when, last, now) {
    if (when.at === undefined)
        return null;
    const at = _today(when, now);
    return at !== null && at > last && at <= now && now - at < LATE_MS ? at : null;
}

// What changed among the displays: "connected", "removed" or "" (nothing, one in the place of another, or none before or after: the session starts, or every display sleeps).
function change(before, now) {
    if (before.length === 0 || now.length === 0)
        return "";
    const came = now.some(n => before.indexOf(n) < 0);
    const went = before.some(n => now.indexOf(n) < 0);
    return came === went ? "" : came ? "connected" : "removed";
}

// The days as the person reads them: "all", "week", "weekend", or "" for a list of names.
function group(days) {
    const key = days.join("");
    return key === "0123456" ? "all" : key === "12345" ? "week" : key === "06" ? "weekend" : "";
}
