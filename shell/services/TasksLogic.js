.pragma library

// The person's tasks (docs/specs/tasks.md). Pure: no QML, no clock, no file; Tasks.qml keeps the state and calls these. The words of a
// day are read in English and in French whatever the session's language, as Search reads its commands.
//
// Task: {id, text, day: "" | "YYYY-MM-DD", first: whether it comes first, made, done: ms since the epoch, 0 while it is to do}.

const MAX_ITEMS = 200;
const TEXT_MAX = 200;
const MAX_FILE_CHARS = 200000;

function two(n) {
    return String(n).padStart(2, "0");
}

function dayOf(date) {
    return date.getFullYear() + "-" + two(date.getMonth() + 1) + "-" + two(date.getDate());
}

// "" is no day; anything that is not a day of the calendar is refused.
function isDay(day) {
    const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(String(day));
    if (m === null)
        return false;
    const d = new Date(Number(m[1]), Number(m[2]) - 1, Number(m[3]), 12);
    return Number(m[1]) >= 2000 && dayOf(d) === String(day);
}

function dateOf(day) {
    const p = String(day).split("-").map(Number);
    return new Date(p[0], p[1] - 1, p[2], 12);
}

function plusDays(day, n) {
    const d = dateOf(day);
    d.setDate(d.getDate() + n);
    return dayOf(d);
}

// Whole days from one day to another.
function between(from, to) {
    return Math.round((dateOf(to) - dateOf(from)) / 86400000);
}

function plain(text) {
    return String(text).replace(/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u2028-\u202e\u2066-\u2069]/g, " ").replace(/\s+/g, " ").trim();
}

// One character for one, lower case, without its accent: an index in the folded text is the same in the typed one.
function fold(text) {
    return Array.from(String(text)).map(c => {
        const f = c === "\u2019" ? "'" : c === "\u00a0" || c === "\u202f" ? " " : c.normalize("NFD").charAt(0).toLowerCase();
        return f.length === c.length ? f : c;
    }).join("");
}

// ---- reading what is typed ------------------------------------------------------------------------------------------

const WEEKDAYS = [["sunday", "dimanche"], ["monday", "lundi"], ["tuesday", "mardi"], ["wednesday", "mercredi"], ["thursday", "jeudi"], ["friday", "vendredi"], ["saturday", "samedi"]];
const DAY_WORDS = "today|aujourd'hui|tomorrow|demain|apres-demain|" + [].concat(...WEEKDAYS).join("|");
const DAY_LAST = new RegExp("(?:^|[ ,;:-]+)(?:(?:for|on|by|pour|avant|le|ce) +){0,2}(" + DAY_WORDS + ")$");
const DAY_FIRST = new RegExp("^(" + DAY_WORDS + ")(?:[ ,;:-]+)");

// The next day that has this name: today's own name is a week from now.
function dayNamed(word, today) {
    if (word === "today" || word === "aujourd'hui")
        return today;
    if (word === "tomorrow" || word === "demain")
        return plusDays(today, 1);
    if (word === "apres-demain")
        return plusDays(today, 2);
    const wanted = WEEKDAYS.findIndex(names => names.indexOf(word) >= 0);
    return plusDays(today, (wanted - dateOf(today).getDay() + 6) % 7 + 1);
}

// {text, day, first} of "call Ewa tomorrow !", or null when nothing is left to do. The day is the last word, or the first one; a "!" at either
// end puts the task first. A day alone is a task ("Friday").
function read(typed, today) {
    let text = plain(typed);
    const marked = text.replace(/^(?:! *)+/, "").replace(/(?: *!)+$/, "").trim();
    const first = marked !== text;
    text = marked;
    let day = "";
    const last = DAY_LAST.exec(fold(text));
    const lead = DAY_FIRST.exec(fold(text));
    if (last !== null && last.index > 0) {
        day = dayNamed(last[1], today);
        text = text.slice(0, last.index).trim();
    } else if (lead !== null) {
        day = dayNamed(lead[1], today);
        text = text.slice(lead[0].length).trim();
    }
    return text === "" ? null : {text: Array.from(text).slice(0, TEXT_MAX).join(""), day: day, first: first};
}

const LEAD = "(?:(?:add|new|create|make|ajoute|ajouter|nouvelle?|cree|creer) +)?(?:(?:a|an|un|une|le|la|the) +)?(?:(?:new|nouvelle) +)?";
const ASKED = new RegExp("^" + LEAD + "(?:tasks?|to-?do|taches?|a faire)(?: *: *| +)(?=[^ ])");

// What Search's text asks to add ("task buy bread tomorrow", "tâche : acheter du pain"), or null.
function asked(typed, today) {
    const text = plain(typed);
    const m = ASKED.exec(fold(text));
    return m === null ? null : read(text.slice(m[0].length), today);
}

// ---- the list -------------------------------------------------------------------------------------------------------

function isOpen(task) {
    return task.done === 0;
}

// Where a task stands: what is due (today, or before), what comes first, what has no day, then the coming days.
function rank(task, today) {
    return task.day !== "" && task.day <= today ? 0 : task.first ? 1 : task.day === "" ? 2 : 3;
}

// The tasks to do in their order, then those done today, the last one first.
function ordered(items, today) {
    const open = items.filter(isOpen).slice();
    open.sort((a, b) => rank(a, today) - rank(b, today) || Number(b.first) - Number(a.first) || (a.day < b.day ? -1 : a.day > b.day ? 1 : 0) || a.made - b.made || a.id - b.id);
    const done = items.filter(t => !isOpen(t)).slice();
    done.sort((a, b) => b.done - a.done || b.id - a.id);
    return open.concat(done);
}

// What today asks for: due, late, or marked to come first.
function pressing(items, today) {
    return ordered(items, today).filter(t => isOpen(t) && rank(t, today) <= 1);
}

function isLate(task, today) {
    return isOpen(task) && task.day !== "" && task.day < today;
}

// Without what was done before today: a done task stays to the end of its day, to be undone.
function swept(items, today) {
    const kept = items.filter(t => isOpen(t) || dayOf(new Date(t.done)) >= today);
    return kept.length === items.length ? items : kept;
}

function added(items, asked, now) {
    if (items.filter(isOpen).length >= MAX_ITEMS)
        return items;
    const id = items.reduce((max, t) => Math.max(max, t.id), 0) + 1;
    return items.concat([{id: id, text: asked.text, day: asked.day, first: asked.first === true, made: now, done: 0}]);
}

function changed(items, id, changes) {
    return items.map(t => t.id === id ? Object.assign({}, t, changes) : t);
}

function removed(items, id) {
    return items.filter(t => t.id !== id);
}

// ---- the file -------------------------------------------------------------------------------------------------------

function serialize(items) {
    return JSON.stringify({v: 1, items: items});
}

// {ok, items}: what does not read as a task is left out; `ok` is false for a file that is not one.
function parse(text) {
    if (String(text).trim() === "")
        return {ok: true, items: []};
    let read = null;
    try {
        read = String(text).length <= MAX_FILE_CHARS ? JSON.parse(text) : null;
    } catch (e) {
        read = null;
    }
    if (read === null || typeof read !== "object" || read.v !== 1 || !Array.isArray(read.items))
        return {ok: false, items: []};
    const whole = n => typeof n === "number" && Number.isSafeInteger(n) && n >= 0;
    const seen = {};
    const items = [];
    for (const t of read.items) {
        if (items.length >= 2 * MAX_ITEMS)
            break;
        if (t === null || typeof t !== "object" || !whole(t.id) || t.id === 0 || seen[t.id] || typeof t.text !== "string" || !whole(t.made) || !whole(t.done))
            continue;
        const words = Array.from(plain(t.text)).slice(0, TEXT_MAX).join("");
        if (words === "" || (t.day !== "" && !isDay(t.day)))
            continue;
        seen[t.id] = true;
        items.push({id: t.id, text: words, day: t.day, first: t.first === true, made: t.made, done: t.done});
    }
    return {ok: true, items: items};
}
