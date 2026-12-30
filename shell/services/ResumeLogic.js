.pragma library
.import "../platform/Minimized.js" as Minimized

// What SessionResume.qml decides (docs/specs/connect.md CN-14, CN-15; ADR-0103 lot C4): what is told of the session here, what is listed
// of another computer's, and on which desktop each thing opens. Pure functions, unit-tested by tests/unit/tst_resume.qml.

// The apps of Grassfield whose windows say what they show (apps/shownwindows.h).
const speakers = ["org.grassfield.Files", "org.grassfield.Preview"];

// Whether a window can be continued elsewhere: its app says what it shows, or plays something that has an address.
function canContinue(app, url) {
    return speakers.indexOf(app) >= 0 || carries(url);
}

// An address that another computer can open: a page, or a file (which is copied).
function carries(url) {
    return typeof url === "string" && /^(https?|file):\/\//.test(url);
}

// Whether an app is a browser, by the categories of its desktop entry: its page can go to a phone too (ContinuePage.qml). A web app in a
// window of its own has no address to give.
function isBrowser(categories) {
    const list = typeof categories === "string" ? categories.split(";") : Array.from(categories || []);
    return list.indexOf("WebBrowser") >= 0;
}

// The device the key sends the page to: where the last one went; before that, the only one, or the only phone. null: the person says it in
// the menu, also when the last one is away (the page does not go to another one by itself).
function pick(devices, last) {
    if (last !== "")
        return devices.find(d => d.id === last) || null;
    const phones = devices.filter(d => d.kind === "phone");
    return devices.length === 1 ? devices[0] : phones.length === 1 ? phones[0] : null;
}

// Lua for Hyprland: `chords` ([[modifiers, key]]) one after the other, to the window `address` alone and only while it is the active one
// (asked again before each: X11 windows share one keyboard, and the keys would go to the one that has it by then).
// A letter goes by its place on the keyboard (config/hypr/grassfield/keys.lua, to_send). "" for no window.
function keysRequest(address, chords) {
    const hex = Minimized.normalizeAddress(address || "");
    if (hex === "")
        return "";
    const quote = s => "\"" + s + "\"";
    return "function() "
        + "local function front() local w = hl.get_active_window(); "
        + "return w ~= nil and (string.lower(tostring(w.address or \"\")):gsub(\"^0x\", \"\")) == " + quote(hex) + " end; "
        + "if not front() then return end; "
        + "local known, keys = pcall(require, \"grassfield.keys\"); "
        + "local function send(mods, key, state) "
        + "if known and type(keys) == \"table\" and keys.to_send then key = keys.to_send(key) end; "
        + "hl.dispatch(hl.dsp.send_key_state({ mods = mods, key = key, state = state, window = " + quote("address:0x" + hex) + " })) end; "
        + "for i, c in ipairs({ " + chords.map(c => "{ " + quote(c[0]) + ", " + quote(c[1]) + " }").join(", ") + " }) do "
        + "local pressed = i == 1; "
        + "if pressed then send(c[1], c[2], \"down\") else hl.timer(function() pressed = front(); if pressed then send(c[1], c[2], \"down\") end end, { timeout = 100 * (i - 1), type = \"oneshot\" }) end; "
        + "hl.timer(function() if pressed then send(c[1], c[2], \"up\") end end, { timeout = 100 * i - 50, type = \"oneshot\" }) "
        + "end end";
}

// The time the clipboard's helper has to put the former copy aside (insertion.h kKeepForPageMs: 4 s) and to take the clipboard, which is four
// exchanges with a compositor that may be busy.
const LEND_WAIT_MS = 11000;

// The page's address is selected and copied: every browser has these keys.
// Insert and not C: a page that keeps the first keys for itself, a terminal in a page, would take Ctrl+C for "stop".
const COPY_ADDRESS = [["CTRL", "L"], ["CTRL", "Insert"]];
// A browser hands each key to its page first: while that page is busy, the address is not selected yet when the copy is asked for, and nothing
// is copied. The copy alone is asked for again after each of these times, until it comes or its helper gives up (insertion.h kCopyMs, 6 s).
const COPY_AGAIN = [["CTRL", "Insert"]];
const COPY_AGAIN_MS = [500, 800, 1200, 1700];
// Then the page has the keyboard back, and its field. Escape only closes the suggestions when they are open, and a second one would go to the
// page when they are not. Chromium has a key for it. In Firefox that key forgets the page's field; opening the find bar and closing it does
// not, suggestions or not.
function leaveAddress(app) {
    if (/chrome|chromium|brave|vivaldi|edge|opera|helium|thorium/i.test(app))
        return [["CTRL", "F6"]];
    if (/firefox|zen|librewolf|waterfox|floorp|icecat|mullvad|tor.?browser/i.test(app))
        return [["CTRL", "F"], ["", "Escape"]];
    return [["", "Escape"]];
}

// What is told of the session: the desktops in order, each with its windows; one whose desktop is not known (minimized, hidden) goes
// with the first. `desktops` [{id, name}] ("" when the person gave it none), `windows` [{desktop, app, name, title, pid, url}].
// An address goes with one window only: a player does not say which of its app's windows plays.
function told(desktops, windows) {
    const out = desktops.map(d => ({id: d.id, name: d.name, windows: []}));
    if (out.length === 0)
        return [];
    const said = {};
    for (const w of windows) {
        const url = carries(w.url) && !said[w.url] ? w.url : "";
        if (url !== "")
            said[url] = true;
        const at = out.find(d => d.id === w.desktop) || out[0];
        at.windows.push({app: w.app, name: w.name, title: w.title, pid: w.pid, url: url});
    }
    return out.filter(d => d.windows.length > 0).map(d => ({name: d.name, windows: d.windows}));
}

// The rows of the list: a heading for each desktop, then its items with their number in the whole session. `installed(app)`: whether
// this computer has the app. `why`: "" (it opens as it is), "copy", "absent" (a folder that is not here), "missing" (the app is not
// installed); the last two cannot be chosen.
function rows(desktops, installed) {
    const out = [];
    let index = 0;
    desktops.forEach((desktop, d) => {
        out.push({heading: true, desktop: d, name: desktop.name, index: -1});
        for (const item of desktop.items) {
            const why = item.kind === "app" && !installed(item.app) ? "missing" : item.standing === "here" ? "" : item.standing;
            out.push(Object.assign({}, item, {heading: false, desktop: d, index: index++, why: why, opens: why === "" || why === "copy"}));
        }
    });
    return out;
}

// Everything that opens is chosen at first.
function firstChoice(rows) {
    return rows.filter(r => !r.heading && r.opens).map(r => r.index);
}

function toggled(chosen, index) {
    return chosen.indexOf(index) >= 0 ? chosen.filter(i => i !== index) : chosen.concat([index]).sort((a, b) => a - b);
}

// The row to go to from `from`, headings and rows that do not open included in the way but never stopped on. `from` when there is none.
function nextRow(rows, from, step) {
    for (let i = from + step; i >= 0 && i < rows.length; i += step) {
        if (!rows[i].heading && rows[i].opens)
            return i;
    }
    return from;
}

// Where the chosen items of each desktop go: {desktop number there: {id (0: one to make), name}}. A desktop with a name goes to the one
// of that name here, or to a new one; without a name, the first goes on the desktop shown now and the others on new ones.
// `here` [{id, name, active}].
function places(rows, chosen, here) {
    const out = {};
    let shownUsed = false;
    const names = rows.filter(r => r.heading);
    for (const row of rows) {
        if (row.heading || chosen.indexOf(row.index) < 0 || out[row.desktop] !== undefined)
            continue;
        const name = names.find(n => n.desktop === row.desktop).name;
        const same = name !== "" ? here.find(d => d.name === name) : undefined;
        const shown = here.find(d => d.active);
        if (same)
            out[row.desktop] = {id: same.id, name: ""};
        else if (name === "" && !shownUsed && shown) {
            out[row.desktop] = {id: shown.id, name: ""};
            shownUsed = true;
        } else
            out[row.desktop] = {id: 0, name: name};
    }
    return out;
}

// The place in `expected` ([{app, desktop, until}]) of a window that has just opened, -1 when nobody waits for it.
function expectedAt(expected, app, now) {
    return expected.findIndex(e => e.app === app && e.until > now);
}
