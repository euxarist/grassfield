.pragma library
.import "Bindings.js" as Bindings

// The person's own keyboard shortcuts (ADR-0097): which ones can change, who has a key already, and the file that holds the changes
// (shortcuts.lua beside keyboard.lua), which Settings writes and config/hypr/grassfield/shortcuts.lua applies by the same rules
// (canonical, valid). Pure functions, tested in tests/unit/tst_ownshortcuts.qml.
//
// An entry is one shortcut of the session: {description, raw, own, now, keys, kept, changed}. `raw`: Grassfield's own keys, as the bindings
// write them ("SUPER + CTRL + code:30"); `now`: the ones it has, "" for none; `keys`: those in words for the list ("Super + K").
// `signs` is what each key of the keyboard in use types, {code: [alone, with Shift]}, null when it is not known: two names of one key
// are then told apart by their names alone.
//
// A command of Search has no keys of Grassfield's (`raw` ""): the person gives it some, and it is an entry from then on. Its action is
// "search:<id> <name>" (Bindings.COMMAND); the id tells the command, the name is only what the lists write.

// Actions whose keys stay: held keys (the switchers), the pointer, the runs of digits.
const FIXED = ["Switch application", "Switch to the previous application", "Next window", "Previous window", "Move window", "Resize window",
    "Go to Desktop 1 to 9", "Move the window to Desktop 1 to 9", "Bring plateau 1 to 4 forward"];
// Actions that always keep these keys, the person's added to them (cahier des charges R-6.14.11): the way out of what is on the screen is never
// lost. As shortcuts.lua KEPT.
const KEPT = {"Lock screen": ["SUPER + CTRL + Q"], "Force Quit Applications": ["SUPER + ALT + ESCAPE", "CTRL + ALT + DELETE"], "Stop the screen recording": ["SUPER + CTRL + ESCAPE"]};
// Where a letter of KEPT goes on a keyboard that has it nowhere (keys.lua, missing).
const PLACE_WITHOUT = {"Q": "code:24"};
// The session's among the group of the text (the others are commands of the application in front, as the whole group of commands).
const IN_TEXT = ["Clipboard history", "Emoji & Characters", "Previous input source", "Next input source", "Start or stop dictation"];

// The longest name of a command in the file, in bytes: the session reads no line over 300.
const NAME_BYTES = 140;

// The length of `text` in UTF-8, as the session counts it.
function bytes(text) {
    return encodeURIComponent(text.replace(/[\ud800-\udfff]/g, "xx")).replace(/%../g, "x").length;
}

// The action of the command `id`, whose name is `title`; "" when there is none by that id. The name is cut so that its line stays one the
// session reads, without what is not seen or turns the text around (as Kept.cleanName); a name with nothing the file can hold is the id.
function commandAction(id, title) {
    let name = String(title).replace(/["\\\u0000-\u001f\u007f-\u009f\u061c\u200b-\u200f\u2028-\u202e\u2060-\u2069\ufeff]+/g, " ").replace(/\s+/g, " ").trim();
    while (bytes(name) > NAME_BYTES)
        name = Array.from(name).slice(0, -1).join("").trim();
    const action = "search:" + id + " " + (name || id);
    return Bindings.commandOf(action) !== "" ? action : "";
}

// Whether two actions are the same one: a command stays itself under another name.
function sameAction(a, b) {
    const command = Bindings.commandOf(a);
    return a === b || (command !== "" && command === Bindings.commandOf(b));
}

// The line of the command `id`, null when the person gave it no keys; and those keys in words, "" for none.
function commandChange(changes, id) {
    return changes.find(c => id !== "" && Bindings.commandOf(c.description) === id) ?? null;
}

function commandKeys(changes, id) {
    return words(commandChange(changes, id)?.now ?? "", null);
}

function ownAction(description) {
    if (Bindings.commandOf(description) !== "")
        return true;
    if (FIXED.indexOf(description) >= 0)
        return false;
    const group = Bindings.GROUPS.find(g => g.items !== null && g.items.indexOf(description) >= 0);
    return group !== undefined && group.id !== "commands" && (group.id !== "text" || IN_TEXT.indexOf(description) >= 0);
}

// Super alone opens Apps: a key let go, with a switch of its own in Keyboard, so it is listed and not changed.
const ALONE = "Super_L";

function editable(entry) {
    return entry.own && entry.raw !== ALONE && !/mouse:/.test(entry.raw);
}

const MODIFIERS = ["SUPER", "CTRL", "ALT", "SHIFT"];
const MASKS = {SUPER: 64, CTRL: 4, ALT: 8, SHIFT: 1};
const SIGNS = {MINUS: "-", EQUAL: "=", PLUS: "+", SLASH: "/", COMMA: ",", BRACKETLEFT: "[", BRACKETRIGHT: "]", COLON: ":", PERIOD: ".", SEMICOLON: ";"};

// {held: ["SUPER"], key: "K"}, or null when it is not modifiers and one key.
function split(raw) {
    const tokens = String(raw).split("+").map(t => t.trim());
    const held = MODIFIERS.filter(m => tokens.indexOf(m) >= 0);
    const rest = tokens.filter(t => MODIFIERS.indexOf(t) < 0);
    return rest.length === 1 && rest[0] !== "" ? {held: held, key: rest[0]} : null;
}

function join(held, key) {
    return MODIFIERS.filter(m => held.indexOf(m) >= 0).concat([key]).join(" + ");
}

// Keys bound by their place, by the name they have on most keyboards (shortcuts.lua PLACES).
const PLACES = {"30": "U", "31": "I", "44": "J", "45": "K", "46": "L", "32": "O", "33": "P"};

// The key in words: the digit of a digit key, what the keyboard has on another key bound by its place, else its name.
function keyName(key, signs) {
    if (key === ALONE)
        return Bindings.NAMES.SUPER;
    const m = /^code:(\d+)$/.exec(key);
    if (!m)
        return Bindings.prettyKey(key);
    const printed = Bindings.printed(Number(m[1]), signs);
    return printed !== key ? printed : PLACES[m[1]] ?? Bindings.prettyKey(key);
}

// "Super + K", "" for none.
function words(raw, signs) {
    const s = split(raw);
    return s === null ? "" : s.held.map(m => Bindings.NAMES[m]).concat([keyName(s.key, signs)]).join(" + ");
}

// One spelling for the same keys (shortcuts.lua M.canonical): by the key's place where the keyboard is known, else by its name.
function canonical(raw, signs) {
    const s = split(raw);
    if (s === null)
        return String(raw);
    const upper = s.key.toUpperCase();
    if (signs) {
        const sign = SIGNS[upper] ?? (upper.length === 1 ? upper.toLowerCase() : "");
        const code = sign !== "" ? Object.keys(signs).find(c => signs[c][0] === sign) : undefined;
        return join(s.held, code !== undefined ? "CODE:" + code : upper);
    }
    return join(s.held, keyName(s.key, null).toUpperCase());
}

// The action that always keeps the keys `raw`, "" for none.
function keeper(raw, signs) {
    const wanted = canonical(raw, signs);
    const at = keys => {
        const s = split(keys);
        const lost = signs && PLACE_WITHOUT[s.key] !== undefined && !Object.keys(signs).some(c => signs[c][0] === s.key.toLowerCase());
        return canonical(lost ? join(s.held, PLACE_WITHOUT[s.key]) : keys, signs);
    };
    return Object.keys(KEPT).find(action => KEPT[action].some(keys => at(keys) === wanted)) ?? "";
}

// Whether the shortcut keeps its own keys beside the ones added to it: those of KEPT, and a media key.
function keeps(entry, signs) {
    return /^XF86/.test(entry.raw) || keeper(entry.raw, signs) === entry.description;
}

// Keys a person may choose (shortcuts.lua M.valid): with Super, or Ctrl and Alt (or one of them with Shift), or a function key; never a
// console's (Ctrl+Alt+F1 to F12).
function valid(raw) {
    const s = split(raw);
    if (s === null || String(raw).length > 64 || !/^(\w+|code:\d{1,3})$/.test(s.key) || /^XF86/.test(s.key))
        return false;
    const has = m => s.held.indexOf(m) >= 0;
    if (/^F\d\d?$/.test(s.key))
        return !(has("CTRL") && has("ALT"));
    return has("SUPER") || ((has("CTRL") || has("ALT")) && s.held.length >= 2);
}

// The spaces around a line are the ones the session knows.
const LINE = /^[ \t\r\v\f]*\{ "([^"\\]*)", "([^"\\]*)", "([^"\\]*)" \},[ \t\r\v\f]*$/;

function lineOf(description, was, now) {
    return "  { \"" + description + "\", \"" + was + "\", \"" + now + "\" },";
}

// shortcuts.lua: [{description, was, now}], `now` "" for switched off; a line the session passes over is passed over here: the line of a
// command has keys and had none, and a command has one line.
function parse(text) {
    const out = [];
    const given = {};
    for (const line of String(text === undefined || text === null ? "" : text).split("\n")) {
        const m = bytes(line) <= 300 ? LINE.exec(line) : null;
        if (!m || (m[3] !== "" && (!valid(m[3]) || given[canonical(m[3])] || keeper(m[3], null) !== "")))
            continue;
        if (/^search:/.test(m[1]) && (Bindings.commandOf(m[1]) === "" || m[2] !== "" || m[3] === "" || out.some(c => sameAction(c.description, m[1]))))
            continue;
        if (m[3] !== "")
            given[canonical(m[3])] = true;
        out.push({description: m[1], was: m[2], now: m[3]});
    }
    return out;
}

// The file's `text` once the commands of `names` ({id: name}) have those names, or are gone (""). Every other line stays as it is.
function renamed(text, names) {
    return String(text).split("\n").map(line => {
        const m = LINE.exec(line);
        const id = m !== null ? Bindings.commandOf(m[1]) : "";
        const title = Object.keys(names).indexOf(id) >= 0 ? names[id] : undefined;
        return title === undefined ? line : title === "" ? null : lineOf(commandAction(id, title), m[2], m[3]);
    }).filter(line => line !== null).join("\n");
}

function serialize(changes) {
    return "-- Generated by Grassfield Settings (Keyboard Shortcuts): the shortcuts that are not Grassfield's own any more, each with its action,\n"
        + "-- the keys it had and the keys it has (none: switched off). Settings rewrites this file.\n"
        + "return {\n" + changes.map(c => lineOf(c.description, c.was, c.now) + "\n").join("") + "}\n";
}

function changeOf(entry, changes, signs) {
    return changes.find(c => sameAction(c.description, entry.description) && canonical(c.was, signs) === canonical(entry.raw, signs)) || null;
}

// The session's shortcuts as Grassfield has them, from the compositor's answer (`reply`: `hyprctl binds -j`) and the changes in force when it
// was asked: an action that has the person's keys goes under its own first ones again, one switched off comes back. [] for no answer.
// A command of Search is there by its line alone: until the compositor has read the file again, its answer has the name and the keys of before.
// Left out: releases (but Super alone), the key maps, what has no name (the applications' own letters), the keypad's twins, and a sign that
// the keyboard does not give on a key alone (the key of the other layout, when there are two): as Bindings.fromBinds.
function entries(reply, changes, signs) {
    let binds = [];
    try {
        binds = JSON.parse(reply);
    } catch (e) {
        return [];
    }
    const out = [];
    const seen = {};
    const add = (description, raw) => {
        const id = description + "\u0000" + canonical(raw, signs);
        if (seen[id])
            return;
        seen[id] = true;
        out.push({description: description, raw: raw, own: ownAction(description)});
    };
    for (const b of (Array.isArray(binds) ? binds : [])) {
        const description = typeof b.description === "string" ? b.description : "";
        const code = b.keycode > 0 ? b.keycode : 0;
        const key = code > 0 ? "code:" + code : typeof b.key === "string" ? b.key : "";
        if (description === "Apps" && !b.submap && /^Super_[LR]$/i.test(key)) {
            add(description, ALONE);
            continue;
        }
        if (description === "" || Bindings.commandOf(description) !== "" || b.submap || b.release === true || key === "" || /^(switch:|KP_)/.test(key) || Bindings.KEYPAD.indexOf(code) >= 0)
            continue;
        const sign = SIGNS[key.toUpperCase()] ?? (/^[a-z]$/i.test(key) ? key.toLowerCase() : "");
        if (sign !== "" && signs && !Object.keys(signs).some(c => signs[c][0] === sign))
            continue;
        const raw = join(MODIFIERS.filter(m => (b.modmask & MASKS[m]) !== 0), key);
        const own = changes.find(c => c.now !== "" && c.description === description && canonical(c.now, signs) === canonical(raw, signs));
        add(description, own ? own.was : raw);
    }
    for (const c of changes) {
        if (Bindings.commandOf(c.description) !== "" || (Bindings.DESCRIPTIONS.indexOf(c.description) >= 0 && split(c.was) !== null))
            add(c.description, c.was);
    }
    return out;
}

// The entries with the command `action`, which has no keys yet or is there already, under the name it had then.
function withCommand(list, action) {
    return list.some(e => sameAction(e.description, action)) ? list : list.concat([{description: action, raw: "", own: true}]);
}

// The entries as they are with the changes, in the same order. A media key stays beside the keys added to it (`now` is then those), and so do
// the keys an action always keeps (`kept`, in words; "" for none and for a shortcut that has only those).
function withChanges(list, changes, signs) {
    const given = {};
    for (const c of changes) {
        if (c.now !== "" && list.some(e => changeOf(e, [c], signs) !== null))
            given[canonical(c.now, signs)] = true;
    }
    return list.map(e => {
        const change = changeOf(e, changes, signs);
        const media = /^XF86/.test(e.raw);
        const stays = !media && keeps(e, signs);
        const added = change !== null && change.now !== "";
        const now = stays ? (added ? change.now : e.raw) : change !== null ? change.now : media || given[canonical(e.raw, signs)] ? "" : e.raw;
        return {description: e.description, raw: e.raw, own: e.own, now: now, keys: words(now, signs), kept: stays && added ? words(e.raw, signs) : "", changed: stays ? added : change !== null};
    });
}

// Who has the keys `raw` now, other than `entry`: {kind, entry, description}. "": nobody; "taken": an action whose shortcut can be given up
// (`entry`); "fixed": one that keeps them; "app": a command of the application in front that no list names (Super with a letter or a digit).
function holder(list, changes, entry, raw, signs) {
    const wanted = canonical(raw, signs);
    const always = keeper(raw, signs);
    if (always !== "" && !(always === entry.description && canonical(entry.raw, signs) === wanted))
        return {kind: "fixed", entry: null, description: always};
    const other = withChanges(list, changes, signs).find(e => e.now !== "" && canonical(e.now, signs) === wanted && !(e.raw === entry.raw && e.description === entry.description));
    if (other !== undefined)
        return {kind: editable(other) ? "taken" : "fixed", entry: other, description: other.description};
    const s = split(raw);
    if (s !== null && s.held[0] === "SUPER" && (s.held.length === 1 || (s.held.length === 2 && s.held[1] === "SHIFT")) && /^[A-Z0-9]$/.test(keyName(s.key, signs).toUpperCase()))
        return {kind: "app", entry: null, description: ""};
    return {kind: "", entry: null, description: ""};
}

// The changes once `entry` has the keys `raw` ("" for none): the action that had them has none; its own keys back are no change. An action whose
// own keys went to another has its line after that one's, and one that the person switched off has its line before all the others: so the first
// has its keys again when the other gives them up, and the second stays off.
function change(list, changes, entry, raw, signs) {
    const without = (all, e) => all.filter(c => changeOf(e, [c], signs) === null);
    const has = (c, keys) => c.now !== "" && canonical(c.now, signs) === canonical(keys, signs);
    const lost = keys => {
        const at = changes.findIndex(c => has(c, keys));
        return at < 0 ? [] : changes.filter((c, i) => i > at && c.now === "" && canonical(c.was, signs) === canonical(keys, signs));
    };
    const back = canonical(raw, signs) === canonical(entry.raw, signs);
    const mine = changeOf(entry, changes, signs);
    const free = mine !== null && mine.now !== "" && !has(mine, raw) ? lost(mine.now) : [];
    let next = without(changes, entry).filter(c => free.indexOf(c) < 0);
    let losers = [];
    if (raw !== "") {
        const other = holder(list, changes, entry, raw, signs);
        if (other.kind === "fixed" || !(valid(raw) || back))
            return changes;
        if (other.kind === "taken") {
            losers = lost(raw).filter(c => next.indexOf(c) >= 0);
            next = without(next, other.entry).filter(c => losers.indexOf(c) < 0);
            const line = {description: other.entry.description, was: other.entry.raw, now: ""};
            if (canonical(line.was, signs) === canonical(raw, signs))
                losers = [line];
            else if (line.was !== "" && keeper(line.was, signs) !== line.description)
                next = [line].concat(next);
        }
    }
    if (keeps(entry, signs) ? raw === "" || back : back)
        return next;
    // A command has the name of its line, which may be newer than the list.
    const line = {description: mine?.description ?? entry.description, was: entry.raw, now: raw};
    return raw === "" ? [line].concat(next) : next.concat([line], losers);
}

// The key of a key press as the file writes it ("K", "code:14", "F5", "LEFT"), "" for one a shortcut cannot have. `key` is Qt's, `place` the
// key's place (xkb's keycode), which finds a digit on a keyboard that types it with Shift, and with `signs` the letter that Hyprland finds
// there, whichever layout is in use.
const PRESSED = {0x01000000: "ESCAPE", 0x01000006: "INSERT", 0x01000009: "PRINT", 0x01000004: "RETURN", 0x01000005: "RETURN", 0x20: "SPACE", 0x01000001: "TAB", 0x01000003: "BACKSPACE", 0x01000007: "DELETE",
    0x01000010: "HOME", 0x01000011: "END", 0x01000012: "LEFT", 0x01000013: "UP", 0x01000014: "RIGHT", 0x01000015: "DOWN", 0x01000016: "PAGE_UP", 0x01000017: "PAGE_DOWN"};

function pressedKey(key, place, signs) {
    const there = signs ? signs[String(place)] : undefined;
    if (there !== undefined && /^[a-z]$/.test(there[0]))
        return there[0].toUpperCase();
    if (key >= 0x41 && key <= 0x5a)
        return String.fromCharCode(key);
    if (place >= 10 && place <= 19)
        return "code:" + place;
    if (key >= 0x30 && key <= 0x39)
        return "code:" + (key === 0x30 ? 19 : key - 0x31 + 10);
    if (key >= 0x01000030 && key <= 0x0100003b)
        return "F" + (key - 0x01000030 + 1);
    return PRESSED[key] || "";
}

// The modifiers held at a key press, as the file writes them; `modifiers` is Qt's.
function heldKeys(modifiers) {
    const bits = {SUPER: 0x10000000, CTRL: 0x04000000, ALT: 0x08000000, SHIFT: 0x02000000};
    return MODIFIERS.filter(m => (modifiers & bits[m]) !== 0);
}

// Whether a key of a press only holds: Shift, Ctrl, Super, Alt, the locks, AltGr and the other keys that choose what a keyboard types.
function isModifier(key) {
    return (key >= 0x01000020 && key <= 0x01000026) || key === 0x01000053 || key === 0x01000054 || (key >= 0x01000056 && key <= 0x01000058) || key === 0x01001103;
}

// The modifier that a key is, "" for another one.
function modifierOf(key) {
    return {0x01000020: "SHIFT", 0x01000021: "CTRL", 0x01000022: "SUPER", 0x01000023: "ALT", 0x01000053: "SUPER", 0x01000054: "SUPER"}[key] ?? "";
}

// The rows of the list to change (ShortcutList with `editing`): one for each action by group, as Bindings.rows makes them, an action without
// keys included; `entry` is the shortcut its Change… changes, null for none: the changed one first, a media key last.
function rows(list, query, tr, label) {
    const plain = text => String(text).normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase();
    const wanted = plain(query).split(/\s+/).filter(w => w !== "");
    const rank = e => (e.changed ? 0 : /^XF86/.test(e.raw) ? 2 : 1);
    const out = [];
    const commands = {title: Bindings.COMMANDS_TITLE, items: list.map(e => e.description).filter(d => Bindings.commandOf(d) !== "")};
    for (const g of Bindings.GROUPS.concat([commands])) {
        for (const description of g.items) {
            const all = list.filter(e => e.description === description);
            const entry = all.filter(editable).map((e, i) => ({e: e, i: i})).sort((a, b) => rank(a.e) - rank(b.e) || a.i - b.i).map(x => x.e)[0] ?? null;
            const keys = Bindings.runs(all.reduce((out, e) => out.concat([e.kept ?? "", /XF86/.test(e.now) ? "" : e.keys]), []).filter(k => k !== "")).map(k => Bindings.shownKeys(k, tr, label));
            if (keys.length === 0 && entry === null)
                continue;
            const row = {group: tr(g.title), title: Bindings.actionName(description, tr), keys: keys, entry: entry};
            const text = plain([row.group, row.title].concat(keys).join(" "));
            if (wanted.every(w => text.indexOf(w) >= 0))
                out.push(row);
        }
    }
    return out;
}

// What a menu writes beside an action of the session whose first keys are `was`: null while it has them, else its keys in words, "" for
// none. The action tells the change, not its first keys, which are others on some keyboards (/ is Shift+: on a French one). An action that
// always keeps its keys shows those.
function menuKeys(changes, action, was) {
    if (KEPT[action] !== undefined)
        return null;
    const change = changes.find(c => c.description === action && !/XF86/.test(c.was));
    if (change)
        return words(change.now, null);
    return changes.some(c => c.now !== "" && canonical(c.now, null) === canonical(was, null)) ? "" : null;
}
