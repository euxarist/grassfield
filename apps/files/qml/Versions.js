.pragma library

// Previous Versions (docs/specs/backup.md, docs/specs/files.md "Previous versions"): what VersionsWindow.qml works out from the
// answers of grassfield-backup. Pure, tested by tests/unit/tst_filesversions.qml.

// The version shown first: the newest one that is not what the file is now. `versions` is newest first.
function firstShown(versions) {
    return versions.length > 1 && versions[0].current === true ? 1 : 0;
}

function destination(destinations, id) {
    for (let i = 0; i < destinations.length; i++) {
        if (destinations[i].id === id)
            return destinations[i];
    }
    return null;
}

// Where a version is read from: a folder or a disk before a server (it answers without a connection, and at once).
function source(version, destinations) {
    if (!version || !version.places || version.places.length === 0)
        return null;
    for (let i = 0; i < version.places.length; i++) {
        const d = destination(destinations, version.places[i].destination);
        if (d && (d.kind === "folder" || d.kind === "disk"))
            return version.places[i];
    }
    return version.places[0];
}

// The names of the places that have a version, in the order of the list.
function placeNames(version, destinations) {
    if (!version || !version.places)
        return [];
    return destinations.filter(d => version.places.some(p => p.destination === d.id)).map(d => d.name);
}

// The places whose versions are not shown, each with its reason.
function silent(destinations) {
    return destinations.filter(d => d.reason !== undefined && d.reason !== "");
}

// The horizon line of the dates: oldest at the start, newest at the end, at most `room` dashes, the date shown always among them.
// `index` counts from the newest (the answer's order). {from, count, current}: from and current count from the oldest.
function dashes(total, index, room) {
    const count = Math.min(total, room);
    const shown = total - 1 - index;
    const from = Math.max(0, Math.min(shown - Math.floor(count / 2), total - count));
    return {from: from, count: count, current: shown - from};
}

// The index, from the newest, of the dash `i` of dashes().
function indexOfDash(total, from, i) {
    return total - 1 - (from + i);
}

function join(path, names) {
    return names.length === 0 ? path : (path === "/" ? "" : path) + "/" + names.join("/");
}

function nameOf(path) {
    return path.substring(path.lastIndexOf("/") + 1);
}

function parentOf(path) {
    const at = path.lastIndexOf("/");
    return at <= 0 ? "/" : path.substring(0, at);
}
