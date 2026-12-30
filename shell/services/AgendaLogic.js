.pragma library

// What the shell makes of the agenda program's answer (docs/specs/agenda.md; ADR-0113). Pure: no QML, no clock. Days are "YYYY-MM-DD", months
// "YYYY-MM".
//
// Event: {id, title, place, start, end (ms), allDay, firstDay, lastDay, calendar, link}.

const MAX_EVENTS = 2000;
const TEXT_MAX = 300;

function two(n) {
    return String(n).padStart(2, "0");
}

function monthOf(date) {
    return date.getFullYear() + "-" + two(date.getMonth() + 1);
}

function isMonth(month) {
    return /^2\d{3}-(0[1-9]|1[0-2])$/.test(String(month));
}

function plusMonths(month, n) {
    const p = String(month).split("-").map(Number);
    return monthOf(new Date(p[0], p[1] - 1 + n, 1, 12));
}

// The days of a month: what the program is asked for.
function daysIn(month) {
    const p = String(month).split("-").map(Number);
    return new Date(p[0], p[1], 0, 12).getDate();
}

function plain(text) {
    return Array.from(String(text).replace(/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u2028-\u202e\u2066-\u2069]/g, " ").replace(/\s+/g, " ").trim()).slice(0, TEXT_MAX).join("");
}

// The events of an answer that are the person's: not cancelled, not refused by them. null for an answer that does not read.
function parse(text) {
    let read = null;
    try {
        read = JSON.parse(text);
    } catch (e) {
        read = null;
    }
    if (read === null || typeof read !== "object" || !Array.isArray(read.events))
        return null;
    const day = d => /^\d{4}-\d{2}-\d{2}$/.test(String(d));
    const out = [];
    for (const e of read.events) {
        if (out.length >= MAX_EVENTS)
            break;
        if (e === null || typeof e !== "object" || typeof e.start !== "number" || typeof e.end !== "number" || !day(e.firstDay) || !day(e.lastDay) || e.lastDay < e.firstDay)
            continue;
        if (e.cancelled === true || e.answer === "declined")
            continue;
        out.push({id: String(e.id), title: plain(e.title ?? ""), place: plain(e.place ?? ""), start: e.start, end: Math.max(e.start, e.end), allDay: e.allDay === true, firstDay: e.firstDay, lastDay: e.lastDay,
            calendar: plain(e.calendar ?? ""), link: /^https:\/\/[^\s"'<>\\]+$/.test(String(e.link ?? "")) ? e.link : ""});
    }
    return out;
}

// Whether an answer says that some events are missing from it (`partial`: the accounts they belong to).
function gaps(text) {
    try {
        const read = JSON.parse(text);
        return read !== null && typeof read === "object" && Array.isArray(read.partial) && read.partial.length > 0;
    } catch (e) {
        return false;
    }
}

// What a day holds, as it goes: the whole days first, then by the hour.
function on(months, day) {
    const events = months[String(day).slice(0, 7)] ?? [];
    return events.filter(e => e.firstDay <= day && e.lastDay >= day).sort((a, b) => Number(b.allDay) - Number(a.allDay) || a.start - b.start || a.end - b.end);
}

// What is left of a day at `now`: the whole days, and what has not ended.
function left(months, day, now) {
    return on(months, day).filter(e => e.allDay || e.end > now);
}

// The meeting that goes on (an hour, and an address to join it), the one that began last; null for none.
function meeting(months, day, now) {
    const going = on(months, day).filter(e => !e.allDay && e.link !== "" && e.start <= now && e.end > now);
    return going.length > 0 ? going[going.length - 1] : null;
}

// Whether to offer its address now: a while before it begins, and until it ends.
function joinable(event, now, early) {
    return event !== null && event.link !== "" && !event.allDay && now >= event.start - early && now < event.end;
}

// The next thing at an hour, from now on, that day or the next; null for none.
function next(months, day, following, now) {
    return on(months, day).concat(on(months, following)).find(e => !e.allDay && e.start > now) ?? null;
}

// Whether the accounts' file holds one.
function hasAccounts(text) {
    try {
        const read = JSON.parse(text);
        return read !== null && typeof read === "object" && Array.isArray(read.accounts) && read.accounts.length > 0;
    } catch (e) {
        return false;
    }
}
