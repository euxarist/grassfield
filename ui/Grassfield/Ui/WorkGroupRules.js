.pragma library

// Work groups (cahier des charges R-6.18.6 to R-6.18.8; ADR-0115; docs/specs/profiles.md): which kind of work an app is for, so that its
// windows open on that group's desktop. Pure, shared by the shell (services/WorkGroups.qml) and Settings: tests/unit/tst_workgroups.qml.
//
// The person's word comes first (`windows.groups.apps`), then the few names below, then the app's own categories (freedesktop.org's Desktop
// Menu Specification, as its desktop entry gives them). "none": its windows stay where they open.

var GROUPS = ["development", "administration", "communication", "research", "creation", "leisure"];
var MAX_APPS = 200;

// The first group that has one of the app's categories, in this order: the precise ones before the wide ones.
var CATEGORIES = [
    ["development", ["Development", "IDE", "Debugger", "RevisionControl", "WebDevelopment", "Building", "TerminalEmulator"]],
    ["communication", ["Email", "InstantMessaging", "Chat", "IRCClient", "Telephony", "VideoConference", "ContactManagement"]],
    ["leisure", ["Game", "Music", "Player", "TV", "Midi", "Tuner"]],
    ["creation", ["Graphics", "AudioVideoEditing", "Photography", "Publishing", "2DGraphics", "3DGraphics", "VectorGraphics", "RasterGraphics", "Sequencer", "Recorder"]],
    ["research", ["WebBrowser", "Science", "Education", "Literature", "Dictionary", "News", "Documentation"]],
    ["administration", ["Office", "Finance", "ProjectManagement", "Spreadsheet", "WordProcessor", "Database", "RemoteAccess", "PackageManager", "Monitor", "System"]],
    ["leisure", ["AudioVideo", "Audio", "Video"]]
];

// Web apps and others whose desktop entry says no category: a word of the entry's id, or of the address it opens.
var NAMES = {
    communication: ["whatsapp", "telegram", "signal", "discord", "slack", "zoom", "teams", "messenger", "googlemessages", "google messages", "hey", "gmail", "outlook", "element", "thunderbird"],
    development: ["github", "gitlab", "vscode", "cursor", "zed", "nvim"],
    research: ["wikipedia", "chatgpt", "perplexity", "claude"],
    creation: ["figma", "canva", "photopea"],
    leisure: ["youtube", "netflix", "spotify", "twitch"],
    administration: ["basecamp", "notion", "trello", "linear"]
};

// What a group and its desktop are called.
function nameOf(group) {
    return {
        development: qsTranslate("WorkGroups", "Development"),
        administration: qsTranslate("WorkGroups", "Administration"),
        communication: qsTranslate("WorkGroups", "Communication"),
        research: qsTranslate("WorkGroups", "Research"),
        creation: qsTranslate("WorkGroups", "Creation"),
        leisure: qsTranslate("WorkGroups", "Leisure")
    }[group] ?? "";
}

function groupOk(id) {
    return id === "none" || GROUPS.indexOf(id) >= 0;
}

// Grassfield's own apps serve every kind of work: their windows stay.
function isOurs(app) {
    return /^org\.grassfield\./.test(app);
}

function byName(app, exec) {
    const words = (app + " " + exec).toLowerCase().split(/[^a-z0-9]+/);
    const id = app.toLowerCase();
    for (const group of GROUPS) {
        if (NAMES[group].some(n => id === n || words.indexOf(n) >= 0))
            return group;
    }
    return "";
}

// The group an app falls in without a word of the person: "none" when nothing says it.
function usualGroup(app, categories, exec) {
    if (app === "" || isOurs(app))
        return "none";
    const named = byName(app, exec ?? "");
    if (named !== "")
        return named;
    const own = Array.isArray(categories) ? categories : [];
    const row = CATEGORIES.find(r => r[1].some(c => own.indexOf(c) >= 0));
    return row !== undefined ? row[0] : "none";
}

// `rules`: windows.groups.apps, [{app, group}].
function groupOf(rules, app, categories, exec) {
    const own = rules.find(r => r.app === app);
    return own !== undefined ? own.group : usualGroup(app, categories, exec);
}

// ---- The person's list ----

function appOk(app) {
    return typeof app === "string" && app !== "" && app.length <= 255 && !/[\u0000-\u001f\u007f-\u009f\u061c\u200e\u200f\u2028\u2029\u202a-\u202e\u2066-\u2069\/]/.test(app);
}

function ruleOk(r) {
    return r !== null && typeof r === "object" && !Array.isArray(r) && Object.keys(r).length === 2 && appOk(r.app) && groupOk(r.group);
}

function problem(list) {
    if (!Array.isArray(list) || list.length > MAX_APPS)
        return "expected at most " + MAX_APPS + " apps";
    if (!list.every(ruleOk))
        return "expected {app, group}";
    return list.some((r, i) => list.findIndex(o => o.app === r.app) !== i) ? "an app is there twice" : "";
}

function normalize(list) {
    return (Array.isArray(list) ? list : []).filter((r, i, all) => ruleOk(r) && all.findIndex(o => ruleOk(o) && o.app === r.app) === i).slice(0, MAX_APPS);
}

// `rules` with `app` in `group`; `usual` (usualGroup) needs no rule of its own.
function withGroup(rules, app, group, usual) {
    const rest = rules.filter(r => r.app !== app);
    const next = group === usual ? rest : rest.concat([{app: app, group: group}]);
    return problem(next) === "" ? next : rules;
}

// ---- Where a window goes ----

// What to do with the window of a group: {desktop} to move it there, {fresh: true} for a new desktop, null to leave it. `where` is the
// desktop it is on, `homes` {group: desktop id}, `there` the ids of the desktops that exist, `others` how many other windows its desktop has.
// The first window of a group makes the desktop it opens on the group's own when nothing else is on it.
function destination(group, where, homes, there, others) {
    if (group === "none" || GROUPS.indexOf(group) < 0)
        return null;
    const home = homes[group];
    if (home !== undefined && there.indexOf(home) >= 0)
        return home === where ? null : {desktop: home};
    const taken = GROUPS.some(g => g !== group && homes[g] === where);
    return others === 0 && !taken ? {desktop: where} : {fresh: true};
}

// Every window to its group's desktop at once. `windows`: [{key, group, where}] of every desktop; `homes` and `there` as above; `fresh` the id of
// the first new desktop. {moves: [{key, from, to}], homes}. A group without a desktop takes the one where it already is the most numerous,
// so that as few windows as possible move.
function plan(windows, homes, there, fresh) {
    const next = {};
    for (const g of GROUPS) {
        if (homes[g] !== undefined && there.indexOf(homes[g]) >= 0)
            next[g] = homes[g];
    }
    const count = (where, g) => windows.filter(w => w.where === where && w.group === g).length;
    let id = fresh;
    for (const g of GROUPS.filter(g => next[g] === undefined && windows.some(w => w.group === g))) {
        const free = there.filter(d => count(d, g) > 0 && !GROUPS.some(o => next[o] === d) && !GROUPS.some(o => count(d, o) > count(d, g)));
        free.sort((a, b) => count(b, g) - count(a, g) || a - b);
        next[g] = free.length > 0 ? free[0] : id++;
    }
    const moves = windows.filter(w => next[w.group] !== undefined && next[w.group] !== w.where).map(w => ({key: w.key, from: w.where, to: next[w.group]}));
    return {moves: moves, homes: next};
}

// ---- What is kept between two runs ----

// {group: {desktop, word}} of the kept text: the desktop of each group and the word it was given ("" when the person had named it). {} for
// anything else; a desktop is one group's only.
function stored(text) {
    let j;
    try {
        j = JSON.parse(String(text));
    } catch (e) {
        return {};
    }
    const out = {};
    if (j === null || typeof j !== "object" || j.v !== 1 || j.homes === null || typeof j.homes !== "object")
        return out;
    for (const g of GROUPS) {
        const h = j.homes[g];
        if (h !== null && typeof h === "object" && Number.isInteger(h.desktop) && h.desktop > 0 && typeof h.word === "string" && !GROUPS.some(o => out[o] !== undefined && out[o].desktop === h.desktop))
            out[g] = {desktop: h.desktop, word: h.word};
    }
    return out;
}
