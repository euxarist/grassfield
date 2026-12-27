.pragma library
.import "Marks.js" as Marks

// The channel of Act (ADR-0094 D-6, docs/specs/act.md): what the shell accepts from grassfield-mcp, kept out of AgentLink.qml so that
// tests/unit/tst_agentlink.qml reads it without Quickshell. The program asks with `agent open <id> <socket>`; the shell connects to
// that socket, reads one line of who asks, then one request per line, each after the answer to the one before. Lines are JSON objects; a
// line that is not one of these forms closes the channel.

const PROTOCOL = 1;
const ID = /^[0-9a-f]{32}$/;
const SOCKET = /^[0-9a-f]{32}\.sock$/;
const TOOL = /^[a-z_]{1,40}$/;
// The longest line either side writes, in characters: a request is a name and a few short values.
const MAX_LINE = 8192;
const MAX_NAME = 64; // UTF-16 units
// The channels open at once: one for each agent at work (a person can have several, each in its terminal).
const MAX_CHANNELS = 8;
// The lines a channel takes in a second, after its first; one more ends it. grassfield-mcp asks at most every 0.25 s (PACE_SECONDS).
const MAX_PER_SECOND = 8;

// A request the shell takes: a 128-bit hex id, and a socket the program made in this user's runtime directory
// ($XDG_RUNTIME_DIR/grassfield/agent/<128-bit hex>.sock). The shell connects to nothing else.
function validOpen(id, path, runtimeDir) {
    if (typeof id !== "string" || typeof path !== "string" || typeof runtimeDir !== "string")
        return false;
    if (!ID.test(id) || runtimeDir === "" || runtimeDir[0] !== "/")
        return false;
    const folder = runtimeDir.replace(/\/+$/, "") + "/grassfield/agent/";
    return path.startsWith(folder) && SOCKET.test(path.slice(folder.length));
}

function _object(line) {
    let o;
    try {
        o = JSON.parse(line);
    } catch (e) {
        return null;
    }
    return o !== null && typeof o === "object" && !Array.isArray(o) ? o : null;
}

function _only(o, fields) {
    return Object.keys(o).every(k => fields.indexOf(k) >= 0);
}

// What a name does not keep: the controls, what draws nothing (blank letters, variation selectors, tags) or reorders what is read, and the
// quotation marks, since the name is shown between two of them and could end its own.
const NO_TEXT = /[\u0000-\u001f\u007f-\u009f\u00ad\u034f\u061c\u115f\u1160\u17b4\u17b5\u180b-\u180f\u200b-\u200f\u2028-\u202e\u2060-\u206f\u2800\u3164\ufe00-\ufe0f\ufeff\uffa0\ufff0-\uffff]|\ud82f[\udca0-\udca3]|\ud834[\udd73-\udd7a]|[\udb40-\udb43][\udc00-\udfff]/g;
// What looks like one goes too: double primes, the Hebrew gershayim, the ditto mark, and two single marks side by side.
const QUOTES = /["\u00ab\u00bb\u02ba\u02dd\u02ee\u05f4\u201c-\u201f\u2033\u2034\u2036\u2037\u2039\u203a\u2057\u275d\u275e\u276e\u276f\u2e42\u3003\u300a-\u300f\u301d-\u301f\ufe41-\ufe44\uff02\uff62\uff63]|\ud83d[\ude76-\ude78]|['`\u00b4\u02b9\u02bb-\u02bd\u02c8\u02ca\u02cb\u05f3\u2032\u2035]{2,}/g;
const SINGLE_QUOTES = /[\u2018-\u201b\u275b\u275c\uff07]/g;
// Marks drawn over the letter before them, more than three in a row: they would cover the lines around. Burmese writes four on a letter.
const PILED = new RegExp("[" + Marks.RANGES + "]{4,}", "gu");
const BURMESE = /^[\u1000-\u109f]/;

// The name a program gives itself, as it can be shown: one line of characters that draw something and do not reorder what is read. It
// proves nothing: any program can give any name.
function cleanName(name) {
    if (typeof name !== "string")
        return "";
    // Short before it is read: what it loses does not count, but a name that long is none.
    const text = name.slice(0, 1024).normalize("NFC").replace(NO_TEXT, " ").replace(SINGLE_QUOTES, "'").replace(QUOTES, " ").replace(PILED, marks => [...marks].slice(0, BURMESE.test(marks) ? 4 : 3).join("")).replace(/\s+/g, " ").trim();
    const last = text.charCodeAt(MAX_NAME - 1);
    // Never half a character.
    return text.slice(0, last >= 0xd800 && last <= 0xdbff ? MAX_NAME - 1 : MAX_NAME).trim();
}

// The first line, `{"hello": <id>, "name": <who>}`: {name}, or null when it is not this channel's.
function hello(line, id) {
    const o = _object(line);
    return o !== null && o.hello === id && _only(o, ["hello", "name"]) ? {name: cleanName(o.name)} : null;
}

// A request, `{"n": <number>, "after": <next>, "tool": <name>, "args": {…}}`: {n, tool, args}, or null. `next`: what the last answer gave to
// repeat, "" while a request is not answered: no other is then taken.
function request(line, next) {
    const o = _object(line);
    if (o === null || next === "" || o.after !== next || !_only(o, ["n", "after", "tool", "args"]) || !Number.isInteger(o.n) || o.n < 1 || typeof o.tool !== "string" || !TOOL.test(o.tool))
        return null;
    const args = o.args === undefined ? {} : o.args;
    return args !== null && typeof args === "object" && !Array.isArray(args) ? {n: o.n, tool: o.tool, args: args} : null;
}

// The program gives up a request the person has not answered yet, `{"cancel": <n>}`: n, or 0 for another line. It is answered "cancelled",
// unless its answer is on its way.
function cancelled(line) {
    const o = _object(line);
    return o !== null && _only(o, ["cancel"]) && Number.isInteger(o.cancel) && o.cancel > 0 ? o.cancel : 0;
}

// What the next request must repeat (`random()`: 0 to 1).
function ticket(random) {
    return Math.floor(random() * 0x100000000).toString(16).padStart(8, "0");
}

function ready(next) {
    return JSON.stringify({ready: PROTOCOL, next: next});
}

// An answer: `result` an object, or `error` one of the words docs/specs/act.md lists.
function result(n, value, next) {
    return JSON.stringify({n: n, result: value, next: next});
}

function error(n, why, next) {
    return JSON.stringify({n: n, error: why, next: next});
}

// The lines in what was received so far: {lines, rest}, or null once a line is longer than one can be (the channel is then closed,
// so that a program that never ends its line fills nothing).
function split(buffer) {
    const parts = buffer.split("\n");
    const rest = parts.pop();
    return rest.length > MAX_LINE || parts.some(p => p.length > MAX_LINE) ? null : {lines: parts, rest: rest};
}
