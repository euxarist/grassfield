.pragma library
.import "Ranking.js" as Ranking

// The people and the numbers that can be called from Search (cahier R-6.16.10, ADR-0111; docs/specs/connect.md). Pure functions, unit-tested by
// tests/unit/tst_searchcallees.qml; Callees.qml asks Grassfield Connect who they are. Return never calls somebody by itself: only when the
// words ask for a call ("call ewa", "appeler ewa"), or once the person has chosen the row.

const VERB = /^(?:call|phone|dial|appel(?:er|le|ez)?|(?:t[\u00e9e]l[\u00e9e]phone[rz]?)(?:\s+[\u00e0a])?)\s+(\S.*)$/i;
// Digits between the marks a number is written with; the code that changes a line's settings ("*21#") is no number.
const BETWEEN = /[\s./()\u2010-\u2013-]+/g;
const NUMBER = /^\+?[0-9]{2,20}$/;
const DATE = /^\d{1,4}[-./]\d{1,2}[-./]\d{1,4}$/;
const ALONE = 8; // the digits that are a phone number without "call" before them

// What is looked for: {words, call (a call is asked for)}.
function asked(query) {
    const text = String(query || "").trim();
    const m = VERB.exec(text);
    return m ? {words: m[1].trim(), call: true} : {words: text, call: false};
}

// The number in what was typed, "" for none.
function number(want) {
    const text = want.words.replace(BETWEEN, "");
    if (!NUMBER.test(text) || !want.call && (text.replace("+", "").length < ALONE || DATE.test(want.words)))
        return "";
    return text;
}

// Whether somebody found for the words before still goes with these: the service answers a moment after each key.
function still(person, words) {
    const digits = words.replace(BETWEEN, "").replace("+", "");
    if (/^[0-9]{3,}$/.test(digits))
        return person.number.indexOf(digits) >= 0;
    const parts = text => Ranking.norm(text).split(/[\s'\u2019.,&()\/_-]+/).filter(w => w !== "");
    const own = parts(person.name), wanted = parts(words);
    return wanted.length > 0 && wanted.every(w => own.some(o => o.startsWith(w)));
}

// The rows: `people` ([{name, number, phone}], Connect's), then the number itself with each phone that can call it (`callers`: [{phone, name}]).
// `t`: the words {call: "Call %1"}.
function rows(want, people, callers, t) {
    const named = phone => (callers.find(c => c.phone === phone) || {name: ""}).name;
    const row = (who, number, phone, under) => ({kind: "call", key: "call:" + phone + ":" + number, title: t.call.arg(who), subtitle: under.filter(u => u !== "").join(" \u00b7 "),
        glyph: "handset", number: number, phone: phone, ordered: want.call});
    const out = people.filter(p => named(p.phone) !== "").map(p => row(p.name, p.number, p.phone, [p.number, named(p.phone)]));
    const typed = number(want);
    if (typed !== "" && !out.some(r => r.number === typed))
        out.push(...callers.map(c => row(typed, typed, c.phone, [c.name])));
    return out;
}
