.pragma library
.import "Ranking.js" as Ranking

// The people and the numbers that can be called from Search (cahier R-6.16.10, ADR-0111; docs/specs/connect.md). Pure functions, unit-tested by
// tests/unit/tst_searchcallees.qml; Callees.qml asks Grassfield Connect who they are. Return never calls somebody by itself: only when the
// words ask for a call ("call ewa", "appeler ewa"), or once the person has chosen the row.

// Verbs only: "phone 2026" and "appel 2026" name a document as well.
const VERB = /^(?:call|dial|appel(?:er|le|ez)|t[\u00e9e]l[\u00e9e]phone(?:[rz]|(?=\s+[\u00e0a]\s))(?:\s+[\u00e0a](?=\s))?)\s+(\S.*)$/i;
// Digits between the marks a number is written with; the code that changes a line's settings ("*21#") is no number. As dialable() has it
// (bridges/connect/src/Calls.cpp): "(0)" after a country's code is not dialled, and "/" is a mark after an area's code only.
const TRUNK = /^(\s*\+[0-9]{1,3})\s*\(0\)/;
const AREA = /^(\s*0[0-9]{2,5})\s*\/\s*(?=[0-9])/;
const BETWEEN = /[\s.()\u2010-\u2013-]+/g;
const NUMBER = /^(?:\+?[0-9]{3,17}|1[0-9])$/;
const DATE = /^\d{1,4}[-./]\d{1,2}[-./]\d{1,4}$/;
const ALONE = 8; // the digits that are a phone number without "call" before them

// What is looked for: {words, call (a call is asked for)}.
function asked(query) {
    const text = String(query || "").trim();
    const m = VERB.exec(text);
    return m ? {words: m[1].trim(), call: true} : {words: text, call: false};
}

// "" for what is no number.
function dialable(text) {
    const out = text.replace(TRUNK, "$1").replace(AREA, "$1").replace(BETWEEN, "");
    return NUMBER.test(out) ? out : "";
}

// The number in what was typed, "" for none.
function number(want) {
    const out = dialable(want.words);
    return want.call || out.replace("+", "").length >= ALONE && !DATE.test(want.words) ? out : "";
}

// The same nine digits at the end (a country's code and a leading zero change with who writes it), or the same short number.
function same(a, b) {
    const x = a.replace("+", ""), y = b.replace("+", "");
    return x === y || Math.min(x.length, y.length) >= 7 && (x.endsWith(y.slice(-9)) || y.endsWith(x.slice(-9)));
}

// Whether somebody found for the words before still goes with these: the service answers a moment after each key.
function still(person, words) {
    const digits = dialable(words).replace("+", "");
    if (digits.length >= 3)
        return person.number.indexOf(digits) >= 0;
    const parts = text => Ranking.norm(text).split(/[\s'\u2019.,&()\/_-]+/).filter(w => w !== "");
    const own = parts(person.name), wanted = parts(words);
    return wanted.length > 0 && wanted.every(w => own.some(o => o.startsWith(w)));
}

// The rows: `people` ([{name, number, phone}], Connect's), and the number itself with each phone that can call it (`callers`: [{phone, name}])
// but the one that knows whose it is. A call to a number was asked for: nobody whose number only holds these digits comes before it.
// `t`: the words {call: "Call %1"}.
function rows(want, people, callers, t) {
    const named = phone => (callers.find(c => c.phone === phone) || {name: ""}).name;
    const row = (who, number, phone, under, key) => ({kind: "call", key: "call:" + phone + ":" + key, title: t.call.arg(who), subtitle: under.filter(u => u !== "").join(" \u00b7 "),
        glyph: "handset", number: number, phone: phone, ordered: want.call});
    const typed = number(want), exact = [], others = [];
    for (const p of people.filter(p => named(p.phone) !== "")) {
        // The row of the number becomes that of whoever has it: the same one, still chosen.
        const own = typed !== "" && same(p.number, typed), first = own && !exact.some(r => r.phone === p.phone);
        (own ? exact : others).push(row(p.name, p.number, p.phone, [p.number, named(p.phone)], first ? typed : p.number + ":" + p.name));
    }
    const itself = typed !== "" ? callers.filter(c => !exact.some(r => r.phone === c.phone)).map(c => row(typed, typed, c.phone, [c.name], typed)) : [];
    return want.call ? exact.concat(itself, others) : exact.concat(others, itself);
}
