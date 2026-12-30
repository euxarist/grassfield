.pragma library

// Pure logic of General > Backups (owner decision Q-129, ADR-0104, docs/specs/backup.md): the answers of grassfield-backup and the
// requests sent to it. No I/O and no words here: the pane and its sheets ask through SystemService.backup, BackupWords.qml says it.

const KINDS = ["folder", "disk", "s3", "sftp", "smb", "webdav", "rclone"];
// The ones that need rclone (ADR-0104 section 8).
const THROUGH_RCLONE = ["smb", "webdav", "rclone"];
// Of the items that did not come back, or were not read, in backup.json.
const MOST_NAMES = 100;

// The answer of any verb: the program's object, or {ok: false, reason: "failed"} for anything that is not one.
function parseAnswer(ok, text) {
    let o = null;
    try {
        o = JSON.parse(text);
    } catch (e) {
        o = null;
    }
    if (o === null || typeof o !== "object" || Array.isArray(o))
        return {ok: false, reason: "failed"};
    if (ok !== true || o.ok !== true)
        return Object.assign({}, o, {ok: false, reason: typeof o.reason === "string" && o.reason !== "" ? o.reason : "failed"});
    return o;
}

function text(v) {
    return typeof v === "string" ? v : "";
}

function count(v) {
    return typeof v === "number" && isFinite(v) && v > 0 ? v : 0;
}

function names(v) {
    return (Array.isArray(v) ? v : []).filter(n => typeof n === "string" && n !== "");
}

// What `state` says, every field present and of its type; null when the answer is not one (`answer` is parseAnswer's).
function parseState(answer) {
    if (!answer.ok || !Array.isArray(answer.destinations))
        return null;
    const places = answer.destinations.filter(d => d && /^[0-9a-f]{8}$/.test(text(d.id)) && KINDS.indexOf(d.kind) >= 0).map(d => ({
                id: d.id,
                kind: d.kind,
                name: text(d.name),
                address: text(d.address),
                presence: text(d.presence),
                sameDisk: d.sameDisk === true,
                sheet: d.sheet === true,
                sheetOlder: d.sheetOlder === true,
                free: count(d.free),
                total: count(d.total),
                bytes: count(d.bytes),
                backups: count(d.backups),
                others: count(d.others),
                unread: count(d.unread),
                unreadNames: names(d.unreadNames).slice(0, MOST_NAMES),
                damaged: count(d.damaged) > 0,
                lastSuccess: count(d.lastSuccess),
                lastResult: text(d.lastResult)
            }));
    const progress = answer.progress && typeof answer.progress === "object" && text(answer.progress.operation) !== "" ? {
        operation: answer.progress.operation,
        phase: text(answer.progress.phase),
        name: text(answer.progress.name),
        fraction: typeof answer.progress.fraction === "number" ? Math.max(-1, Math.min(1, answer.progress.fraction)) : -1,
        done: count(answer.progress.done),
        total: count(answer.progress.total)
    } : null;
    const r = answer.lastRestore && typeof answer.lastRestore === "object" ? answer.lastRestore : {};
    return {
        home: text(answer.home),
        host: text(answer.host),
        places: places,
        automatic: answer.automatic !== false,
        pausedUntil: count(answer.pausedUntil),
        sheet: answer.sheet === true,
        // The recovery sheet's file while it is on the disk of the files, "" else.
        sheetHere: text(answer.sheetHere),
        sheetAway: answer.sheetAway === true,
        sheetOlder: answer.sheetOlder === true,
        excludes: names(answer.excludes),
        // The other disks that open in the home: not saved.
        mounts: names(answer.mounts),
        keep: answer.keep === "all" ? "all" : "year",
        rclone: answer.rclone === true,
        waiting: text(answer.waiting),
        lastSuccess: count(answer.lastSuccess),
        next: count(answer.next),
        running: answer.running === true,
        progress: answer.running === true ? progress : null,
        lastRestore: count(r.time) > 0 ? {time: r.time, folder: text(r.folder), mode: text(r.mode), replaced: count(r.replaced), reason: text(r.reason), missed: count(r.missed),
            missedNames: names(r.missedNames).slice(0, MOST_NAMES)} : null
    };
}

// The state of one place, a word BackupWords turns into a sentence. Damaged backups come first: a date after them would be taken for good.
function placeState(place) {
    return place.damaged ? "damaged" : lastState(place);
}

// The same without the damage: where it is now comes before how the last run went.
function lastState(place) {
    if (place.presence === "absent" || place.presence === "missing")
        return place.presence;
    if (!place.sheet)
        return "nosheet";
    if (place.lastResult === "" && place.lastSuccess === 0)
        return "new";
    return place.lastResult === "" ? "ok" : place.lastResult;
}

// No place gets a backup before the recovery sheet is saved. When some do already, only the others wait: their rows say it.
function waitsForSheet(state) {
    return !state.sheet && !(state.places.some(p => p.sheet) && state.places.some(p => !p.sheet));
}

// The first place whose backups are damaged, null for none.
function damagedPlace(state) {
    return state.places.find(p => p.damaged) ?? null;
}

// Backups can be read there now, as far as one can tell without asking a server.
function canRestoreFrom(place) {
    return place.presence !== "absent" && place.presence !== "missing";
}

// Every place is on the disk of the files: the loss of the disk takes both.
function onlyOnSameDisk(state) {
    return state.places.length > 0 && state.places.every(p => p.sameDisk);
}

// What the pane says first: "running", "restoring", "damaged", "none" (never backed up) or "last".
function headline(state) {
    if (state.running)
        return state.progress !== null && state.progress.operation === "restore" ? "restoring" : "running";
    if (damagedPlace(state) !== null)
        return "damaged";
    return state.lastSuccess > 0 ? "last" : "none";
}

// The line under it: why no automatic backup comes, or when the next one does; "" for nothing to say.
function outlook(state, now) {
    if (waitsForSheet(state))
        return "sheet";
    if (!state.automatic)
        return "off";
    if (state.pausedUntil > now)
        return "paused";
    if (state.waiting !== "")
        return "waiting";
    return state.next > now ? "next" : "";
}

// An address without encryption (an online storage's, a WebDAV server's): the person has to accept it.
function isPlain(address) {
    return /^\s*(http|dav|webdav):/i.test(text(address));
}

// The clouds of the person's own rclone (`clouds`), as a list's choices.
function parseClouds(answer) {
    if (!answer.ok || !Array.isArray(answer.clouds))
        return [];
    return answer.clouds.filter(c => c && text(c.name) !== "").map(c => ({id: c.name, text: c.name}));
}

// The request that adds a place, from the sheet's fields (strings, and `plain`); null while one it needs is empty.
function setupRequest(kind, f, connect) {
    const t = name => text(f[name]).trim();
    let r = null;
    if (kind === "folder" && t("path") !== "")
        r = {kind: "folder", path: f.path};
    else if (kind === "s3" && t("endpoint") !== "" && t("bucket") !== "" && t("accessKey") !== "" && t("secretKey") !== ""
        && (f.plain === true || !isPlain(f.endpoint)))
        r = {kind: "s3", endpoint: t("endpoint"), bucket: t("bucket"), region: t("region"), folder: t("folder"), accessKey: t("accessKey"), secretKey: t("secretKey"),
            plain: isPlain(f.endpoint)};
    else if (kind === "sftp" && t("host") !== "" && t("user") !== "" && /^[0-9]{0,5}$/.test(t("port")))
        r = {kind: "sftp", host: t("host"), user: t("user"), port: Number(t("port")), folder: t("folder")};
    else if (kind === "smb" && t("host") !== "" && t("user") !== "")
        r = {kind: "smb", host: t("host"), user: t("user"), password: text(f.password), folder: t("folder")};
    else if (kind === "webdav" && t("endpoint") !== "" && t("user") !== "" && text(f.password) !== "" && (f.plain === true || !isPlain(f.endpoint)))
        r = {kind: "webdav", endpoint: t("endpoint"), user: t("user"), password: text(f.password), folder: t("folder"), plain: isPlain(f.endpoint)};
    else if (kind === "rclone" && t("remote") !== "")
        r = {kind: "rclone", remote: t("remote"), folder: t("folder")};
    if (r === null)
        return null;
    r.name = t("name");
    if (connect) {
        r.connect = true;
        if (t("sheet") !== "")
            r.sheet = f.sheet;
        else if (t("key") !== "")
            r.key = t("key");
        else
            return null;
    }
    return r;
}

// The backups of a place (`snapshots`), newest first; `from`: the other computer that made it, "" for this one. Several of one name get a number each.
function parseBackups(answer) {
    if (!answer.ok || !Array.isArray(answer.snapshots))
        return [];
    const list = answer.snapshots.filter(s => s && /^[0-9a-f]{8,64}$/.test(text(s.id)) && count(s.time) > 0);
    const others = new Map(); // a computer's name: the identifiers of those that have it
    for (const s of list.filter(s => s.own !== true)) {
        const same = others.get(text(s.host)) ?? [];
        others.set(text(s.host), same.includes(text(s.owner)) ? same : same.concat(text(s.owner)));
    }
    const from = s => {
        const same = others.get(text(s.host));
        return text(s.host) + (same.length < 2 ? "" : " (" + (same.indexOf(text(s.owner)) + 1) + ")");
    };
    return list.map(s => ({id: s.id, time: s.time, own: s.own === true, owner: text(s.owner), from: s.own === true ? "" : from(s), files: count(s.files), bytes: count(s.bytes)}));
}

// More than one computer keeps its backups there, or one that was set up again: two of one name are told apart by the identifier of each.
function ofSeveralComputers(list) {
    return list.some(s => s.own !== list[0].own || s.owner !== list[0].owner || s.from !== list[0].from);
}

// The one proposed first: the newest. None when several computers are there: a computer that is new has a backup too, nearly empty, and
// only the person knows whose files they want.
function firstBackup(list) {
    return list.length > 0 && !ofSeveralComputers(list) ? list[0].id : "";
}

// How many backups "One year" would remove (`older`): {known, count, unknown: the places that could not be asked}.
function parseOlder(answer) {
    return {known: answer.ok === true, count: count(answer.count), unknown: names(answer.unknown)};
}

// The name proposed for the recovery sheet's file: `title`, whose it is and its date, so that a sheet never takes the place of another one's;
// `n`: from 2 on, when a file of that name holds other keys all the same.
function sheetName(title, host, date, n) {
    const whose = [text(host).replace(/[^A-Za-z0-9._-]/g, ""), date].filter(s => s !== "").join(" ");
    return title + " (" + whose + ")" + (n > 1 ? " " + n : "") + ".txt";
}

// "/home/ada/Videos" as "Videos", inside the home; the whole path elsewhere.
function shortPath(path, home) {
    return home !== "" && path.indexOf(home + "/") === 0 ? path.substring(home.length + 1) : path;
}

// The path of a dialog's file:// URL; "" for any other URL.
function pathOf(url) {
    const s = String(url);
    return s.indexOf("file:///") === 0 ? decodeURIComponent(s.substring(7)).replace(/(.)\/+$/, "$1") : "";
}
