.pragma library

// Pure logic of Backups > System Snapshots… (owner decision Q-130, ADR-0105, docs/specs/backup.md): the answer of the root helper
// grassfield-snapshot-helper, which holds snapper's own list. No I/O and no words here.

const MAX = 200;
const STARTERS = ["systemd-boot", "limine"];

// "2026-12-26 20:02:06", in UTC (snapper --utc --iso); 0 for anything else.
function timeOf(text) {
    const m = /^(\d{4})-(\d\d)-(\d\d) (\d\d):(\d\d):(\d\d)$/.exec(typeof text === "string" ? text : "");
    return m ? Date.UTC(+m[1], +m[2] - 1, +m[3], +m[4], +m[5], +m[6]) : 0;
}

function isNumber(n) {
    return typeof n === "number" && Number.isInteger(n) && n >= 1 && n <= 999999999;
}

// Where a snapshot comes from: "settings" (made here), "update" and Omarchy's version (made by Omarchy or Software Update, which
// name it so), or "other" and its description as it is, on one line.
function origin(description) {
    const d = typeof description === "string" ? description : "";
    if (d === "Grassfield Settings")
        return {kind: "settings", detail: ""};
    if (/^\d{1,4}(\.\d{1,4}){1,3}([-+.][0-9A-Za-z.+-]{1,24})?$/.test(d))
        return {kind: "update", detail: d};
    return {kind: "other", detail: d.replace(/[\u0000-\u001f\u007f-\u009f\u200e\u200f\u202a-\u202e\u2066-\u2069]+/g, " ").trim().substring(0, 120)};
}

// The list, newest first; null when the answer is not one (`answer` is Backups.parseAnswer's). `starter`: what starts the computer,
// "" when it is not known; `made`: the snapshot just made, `armed`: the one that the next start uses, 0 for none.
function parse(answer) {
    if (!answer.ok || !answer.snapshots || !Array.isArray(answer.snapshots.root))
        return null;
    const startable = Array.isArray(answer.startable) ? answer.startable.filter(isNumber) : [];
    const list = answer.snapshots.root.filter(s => s && isNumber(s.number)).sort((a, b) => b.number - a.number).slice(0, MAX).map(s => ({
                number: s.number,
                time: timeOf(s.date),
                origin: origin(s.description),
                startable: answer.starter === "systemd-boot" && startable.indexOf(s.number) >= 0
            }));
    return {
        starter: STARTERS.indexOf(answer.starter) >= 0 ? answer.starter : "",
        made: isNumber(answer.made) ? answer.made : 0,
        armed: isNumber(answer.armed) ? answer.armed : 0,
        list: list
    };
}
