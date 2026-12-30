.pragma library
.import "../notifications/Sanitizer.js" as Sanitizer

// The person's memos, messages and notifications as José looks through them (ADR-0113 D-11, docs/specs/jose.md section 9): items for Passages.openOwn, the newest first. Pure,
// unit-tested (tests/unit/tst_joseaffairs.qml); Affairs.qml reads them. `words`: {memo, messages, notification, withWhom ("%1, %2"), me}; `day` and `clock`: a time as the person reads it.

// The answer of affairs.py, null when it is none.
function parse(text) {
    let said = null;
    try {
        said = JSON.parse(text);
    } catch (e) {
        return null;
    }
    const list = v => Array.isArray(v) ? v : [];
    return said === null || typeof said !== "object" ? null : {memos: list(said.memos), messages: list(said.messages), late: said.late === true};
}

function memos(list, words, day) {
    return list.map(m => ({from: words.memo, head: day(m.time), text: m.text, time: m.time}));
}

// A conversation by days: a message alone ("yes, at five") says little without those around it.
function messages(list, words, day, clock) {
    const out = [];
    for (const talk of list) {
        let now = null;
        for (const line of talk.lines) {
            const date = day(line.time);
            if (now === null || now.day !== date) {
                now = {from: words.messages, head: words.withWhom.replace(/%[12]/g, m => m === "%1" ? talk.with : date), text: "", time: 0, day: date};
                out.push(now);
            }
            now.text += (now.text === "" ? "" : "\n") + (line.from === "" ? words.me : line.from) + ", " + clock(line.time) + ": " + line.text;
            now.time = line.time;
        }
    }
    return out;
}

// `history`: the notifications of the Feed (shell/notifications/History.js); `shown`: whether an app's words may show, by its name. One that came back without its words says nothing.
function notifications(history, shown, words, day, clock) {
    return history.filter(e => shown(e.appName)).map(e => ({
                from: words.notification,
                head: e.appName + ", " + day(e.time) + ", " + clock(e.time),
                text: [e.summary, Sanitizer.plain(e.body)].filter(t => String(t ?? "").trim() !== "").join("\n"),
                time: e.time
            })).filter(e => e.text !== "");
}

function newest(items) {
    return items.slice().sort((a, b) => b.time - a.time);
}
