.pragma library

// Pure logic of Agenda (ADR-0113, docs/specs/agenda.md): the answers of grassfield-agenda and the requests sent to it. No I/O and no words
// here: the pane and its sheets ask through SystemService.agenda, AgendaWords.qml says it.

// Where calendars come from, as people name it: how the program reads it (`kind`), and the server's address where there is only one.
const PROVIDERS = {
    google: {kind: "address"},
    icloud: {kind: "caldav", address: "https://caldav.icloud.com/"},
    nextcloud: {kind: "caldav"},
    outlook: {kind: "address"},
    server: {kind: "caldav"},
    address: {kind: "address"},
    file: {kind: "file"}
};
const STATES = ["ok", "refused", "unreachable", "unreadable", "locked", "never"];
// What the program gives: 20 accounts of 50 calendars at most, with names of 60 and 254 characters.
const MOST_ACCOUNTS = 20;
const MOST_CALENDARS = 50;
const MOST_TEXT = 254;

// The answer of any verb: the program's object, or null for anything that is not one.
function parseAnswer(text) {
    try {
        const o = JSON.parse(text);
        return o !== null && typeof o === "object" && !Array.isArray(o) ? o : null;
    } catch (e) {
        return null;
    }
}

// Why something did not work, from its answer (null included): "" when it did.
function whyNot(answer) {
    if (answer === null)
        return "failed";
    if (answer.ok !== false)
        return "";
    return text(answer.why) || text(answer.reason) || "failed";
}

function text(v) {
    return typeof v === "string" ? v.slice(0, MOST_TEXT) : "";
}

function isId(v) {
    return typeof v === "string" && /^[a-z0-9]{1,32}$/.test(v);
}

// The accounts of an answer, every field present and of its type; null when it has none.
function parseAccounts(answer) {
    if (answer === null || !Array.isArray(answer.accounts))
        return null;
    return answer.accounts.filter(a => a && isId(a.id) && ["caldav", "address", "file"].indexOf(a.kind) >= 0).slice(0, MOST_ACCOUNTS).map(a => ({
                id: a.id,
                kind: a.kind,
                name: text(a.name),
                host: text(a.host),
                user: text(a.user),
                state: STATES.indexOf(a.state) >= 0 ? a.state : "never",
                read: typeof a.read === "number" && isFinite(a.read) && a.read > 0 ? a.read : 0,
                calendars: (Array.isArray(a.calendars) ? a.calendars : []).filter(c => c && isId(c.id)).slice(0, MOST_CALENDARS).map(c => ({
                            id: c.id,
                            name: text(c.name),
                            shown: c.shown === true
                        }))
            }));
}

// The same accounts with a calendar shown or not: what the pane draws until the program answers.
function withShown(accounts, account, calendar, on) {
    return accounts.map(a => a.id !== account ? a : Object.assign({}, a, {calendars: a.calendars.map(c => c.id !== calendar ? c : Object.assign({}, c, {shown: on}))}));
}

// A chosen file's path, from its URL; "" for what is not a file of this computer.
function pathOf(url) {
    const s = String(url);
    return s.startsWith("file:///") ? decodeURIComponent(s.slice(7)) : "";
}

// The request `add` reads, from the fields of the sheet; null while one is missing. A password keeps its spaces.
function addRequest(provider, fields) {
    const p = PROVIDERS[provider];
    if (p === undefined)
        return null;
    const name = (fields.name || "").trim();
    if (p.kind === "file")
        return fields.path ? {kind: "file", address: fields.path, name: name} : null;
    if (p.kind === "address")
        return (fields.secret || "").trim() !== "" ? {kind: "address", address: fields.secret.trim(), name: name} : null;
    const address = p.address || (fields.address || "").trim();
    const user = (fields.user || "").trim();
    return address !== "" && user !== "" && fields.password ? {kind: "caldav", address: address, user: user, password: fields.password, name: name} : null;
}

// The same for an account that is there and was refused: its new password, or its new address.
function againRequest(account, fields) {
    if (account.kind === "caldav")
        return fields.password ? {id: account.id, password: fields.password} : null;
    return account.kind === "address" && (fields.secret || "").trim() !== "" ? {id: account.id, address: fields.secret.trim()} : null;
}
