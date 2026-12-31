import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/settings/qml/Backups.js" as Backups
import "../../apps/settings/qml" as SettingsQml

// Settings > General > Backups (owner decision Q-129, ADR-0104, docs/specs/backup.md): the pure rules (Backups.js: the answers, the
// states, the requests), then the pane and its sheets over a fake backend: nothing set up, set up, running, a refusal, damage; a place added
// and its keys emptied from the fields, the recovery sheet, the folders left out, a restore, what one year removes; and nothing in a dev
// session.
TestCase {
    id: testCase
    name: "SettingsBackups"
    width: 700
    height: 900
    visible: true
    when: windowShown

    readonly property double hour: 3600000

    function place(extra) {
        return Object.assign({id: "0a1b2c3d", kind: "disk", name: "Blue disk", address: "/run/media/ada/Blue/Grassfield Backups", presence: "present", sheet: true,
            free: 4e11, total: 1e12, bytes: 2e11, backups: 31, lastSuccess: Date.now() - testCase.hour, lastResult: "ok"}, extra || {});
    }

    function stateJson(extra) {
        return JSON.stringify(Object.assign({ok: true, home: "/home/ada", destinations: [place(), place({id: "11112222", kind: "s3", name: "Cloud", presence: undefined, address: "s3.example.com/files"})],
            automatic: true, pausedUntil: 0, sheet: true, excludes: ["/home/ada/Videos"], waiting: "", lastSuccess: Date.now() - testCase.hour, next: Date.now() + testCase.hour,
            running: false, lastRestore: {}}, extra || {}));
    }

    function parsed(extra) {
        return Backups.parseState(Backups.parseAnswer(true, stateJson(extra)));
    }

    function test_answers() {
        compare(Backups.parseAnswer(true, "nope"), {ok: false, reason: "failed"});
        compare(Backups.parseAnswer(true, "[1]").ok, false);
        compare(Backups.parseAnswer(false, '{"ok":false,"reason":"full"}').reason, "full");
        compare(Backups.parseAnswer(false, '{"ok":true}').ok, false, "the exit status counts too");
        compare(Backups.parseState(Backups.parseAnswer(true, '{"ok":true}')), null);
        const s = parsed({destinations: [place(), {id: "x", kind: "disk"}, {id: "aaaaaaaa", kind: "tape"}, null]});
        compare(s.places.length, 1, "malformed places dropped");
        compare(s.places[0].damaged, false);
        compare(Backups.parseBackups({ok: true, snapshots: [{id: "abcdef0123", time: 5, host: "moss"}, {id: "zz", time: 5}, {id: "abcdef0123", time: 0}]}).length, 1);
        // Whose they are; several computers: none is chosen for the person, whatever this one made since it is there.
        const list = Backups.parseBackups({ok: true, snapshots: [{id: "aaaaaaaa", time: 9, host: "moss"}, {id: "bbbbbbbb", time: 5, host: "moss", own: true}]});
        compare(list.map(s => s.from), ["moss", ""]);
        compare(Backups.firstBackup(list), "");
        compare(Backups.firstBackup(Backups.parseBackups({ok: true, snapshots: [{id: "aaaaaaaa", time: 9, host: "moss"}, {id: "bbbbbbbb", time: 5, host: "fern"}]})), "");
        compare(Backups.firstBackup(Backups.parseBackups({ok: true, snapshots: [{id: "aaaaaaaa", time: 9, host: "moss", owner: "one"}, {id: "bbbbbbbb", time: 5, host: "moss", owner: "two"}]})), "",
            "two computers of one name");
        const twins = Backups.parseBackups({ok: true, snapshots: [{id: "aaaaaaaa", time: 9, host: "moss", owner: "one"}, {id: "bbbbbbbb", time: 7, host: "moss", own: true, owner: "me"},
            {id: "cccccccc", time: 6, host: "fern", owner: "three"}, {id: "dddddddd", time: 5, host: "moss", owner: "two"}, {id: "eeeeeeee", time: 4, host: "moss", owner: "one"}]});
        compare(twins.map(s => s.from), ["moss (1)", "", "fern", "moss (2)", "moss (1)"], "which are told apart where the person chooses");
        compare(Backups.firstBackup(list.slice(0, 1)), "aaaaaaaa");
        compare(Backups.firstBackup([]), "");
    }

    function test_states() {
        compare(Backups.placeState(parsed().places[0]), "ok");
        compare(Backups.placeState(place({presence: "absent", lastResult: "full"})), "absent", "where it is comes first");
        compare(Backups.placeState(place({lastResult: "", lastSuccess: 0})), "new");
        compare(Backups.placeState(place({lastResult: "offline"})), "offline");
        compare(Backups.placeState(place({damaged: 1})), "damaged", "before any date");
        compare(Backups.placeState(place({damaged: 1, presence: "absent"})), "damaged");
        compare(Backups.lastState(place({damaged: 1})), "ok");
        compare(Backups.placeState(place({sheet: false, lastResult: "", lastSuccess: 0})), "nosheet");
        const now = Date.now();
        compare(Backups.outlook(parsed(), now), "next");
        compare(Backups.outlook(parsed({sheet: false, automatic: false}), now), "sheet");
        compare(Backups.outlook(parsed({automatic: false}), now), "off");
        compare(Backups.outlook(parsed({pausedUntil: now + 5000}), now), "paused");
        compare(Backups.outlook(parsed({waiting: "battery"}), now), "waiting");
        compare(Backups.outlook(parsed({next: 0}), now), "");
        compare(Backups.headline(parsed({lastSuccess: 0})), "none");
        compare(Backups.headline(parsed({destinations: [place(), place({id: "11112222", damaged: 1})]})), "damaged");
        // A second key: its place waits, the other one goes on.
        verify(Backups.waitsForSheet(parsed({sheet: false, destinations: [place({sheet: false})]})));
        const both = parsed({sheet: false, destinations: [place(), place({id: "11112222", sheet: false})]});
        verify(!Backups.waitsForSheet(both));
        compare(Backups.outlook(both, now), "next");
        compare(Backups.headline(parsed({running: true, progress: {operation: "restore", phase: "restore"}})), "restoring");
        compare(parsed({progress: {operation: "backup", phase: "backup"}}).progress, null, "a progress left by a run that ended says nothing");
        verify(Backups.onlyOnSameDisk(parsed({destinations: [place({sameDisk: true})]})));
        verify(!Backups.onlyOnSameDisk(parsed()));
        compare(Backups.shortPath("/home/ada/Videos", "/home/ada"), "Videos");
        compare(Backups.shortPath("/home/adam/Videos", "/home/ada"), "/home/adam/Videos");
        compare(Backups.pathOf("file:///run/media/Blue%20disk/"), "/run/media/Blue disk");
        compare(Backups.pathOf("smb://nas/x"), "");
    }

    function test_sheetName() {
        compare(Backups.sheetName("Recovery sheet", "moss", "2026-12-29", 1), "Recovery sheet (moss 2026-12-29).txt");
        compare(Backups.sheetName("Recovery sheet", "", "2026-12-29", 1), "Recovery sheet (2026-12-29).txt");
        compare(Backups.sheetName("Recovery sheet", "../a b", "2026-12-29", 2), "Recovery sheet (..ab 2026-12-29) 2.txt");
    }

    function test_requests() {
        compare(Backups.setupRequest("folder", {path: ""}, false), null);
        compare(Backups.setupRequest("folder", {path: "/a b ", name: " USB "}, false), {kind: "folder", path: "/a b ", name: "USB"}, "a path keeps its spaces");
        compare(Backups.setupRequest("folder", {path: "/a"}, true), null, "existing backups need their key");
        compare(Backups.setupRequest("folder", {path: "/a", key: "abc"}, true).key, "abc");
        compare(Backups.setupRequest("folder", {path: "/a", key: "abc", sheet: "/s.txt"}, true), {kind: "folder", path: "/a", name: "", connect: true, sheet: "/s.txt"});
        const s3 = {endpoint: "https://e", bucket: "b", accessKey: "k"};
        compare(Backups.setupRequest("s3", s3, false), null);
        compare(Backups.setupRequest("s3", Object.assign({secretKey: "s"}, s3), false).secretKey, "s");
        compare(Backups.setupRequest("s3", Object.assign({secretKey: "s"}, s3), false).plain, false);
        const plain = Object.assign({secretKey: "s"}, s3, {endpoint: "HTTP://nas:9000"});
        compare(Backups.setupRequest("s3", plain, false), null, "no encryption: the person has to accept it");
        compare(Backups.setupRequest("s3", Object.assign({plain: true}, plain), false).plain, true);
        compare(Backups.setupRequest("sftp", {host: "h", user: "u", port: ""}, false).port, 0);
        compare(Backups.setupRequest("sftp", {host: "h", user: "u", port: "x"}, false), null);
        compare(Backups.setupRequest("tape", {}, false), null);
    }

    Component {
        id: fakeBackend
        QtObject {
            property bool devSession: false
            property bool backupTool: true
            property string grassfieldStateDir: "/state"
            property var pendingActions: ({})
            property var calls: []
            property var watched: []
            signal finished(string tag, bool ok, string output)
            signal failed(string tag, string reason)
            signal failureDetail(string tag, string detail)
            signal fileChanged(string path)
            signal suppressed(string what)
            function backup(verb: string, args: var, request: var, tag: string): bool {
                calls.push({verb: verb, args: args, request: request, tag: tag});
                return true;
            }
            function watch(path: string): bool {
                watched.push(path);
                return true;
            }
        }
    }

    Component {
        id: serviceComp
        SettingsQml.SystemService {}
    }
    Component {
        id: pageComp
        SettingsQml.BackupsPage {}
    }
    Component {
        id: addComp
        SettingsQml.AddBackupPlaceSheet {}
    }
    Component {
        id: recoveryComp
        SettingsQml.RecoverySheet {}
    }
    Component {
        id: placeComp
        SettingsQml.BackupPlaceSheet {}
    }
    Component {
        id: removeComp
        SettingsQml.RemoveBackupPlaceSheet {}
    }
    Component {
        id: exclusionsComp
        SettingsQml.BackupExclusionsSheet {}
    }
    Component {
        id: keepYearComp
        SettingsQml.KeepYearSheet {}
    }
    Component {
        id: restoreComp
        SettingsQml.BackupRestoreSheet {}
    }

    function make(comp, dev, props) {
        const backend = createTemporaryObject(fakeBackend, testCase, {devSession: dev === true});
        const system = createTemporaryObject(serviceComp, testCase, {backend: backend});
        const all = {width: testCase.width, height: testCase.height};
        if (comp === pageComp)
            all.backend = backend;
        if (comp !== placeComp)
            all.system = system;
        const item = createTemporaryObject(comp, testCase, Object.assign(all, props || {}));
        verify(item);
        return {backend: backend, item: item};
    }

    function findAll(item, pred, out) {
        out = out || [];
        if (!item || item.visible === false)
            return out;
        if (pred(item))
            out.push(item);
        const kids = item.children || [];
        for (let i = 0; i < kids.length; i++)
            findAll(kids[i], pred, out);
        return out;
    }
    function button(item, text) {
        return findAll(item, i => i.push !== undefined && i.text === text)[0] ?? null;
    }
    function named(item, name) {
        return findAll(item, i => i.objectName === name)[0] ?? null;
    }
    // Every text shown, for a search of a word.
    function words(item) {
        return findAll(item, i => typeof i.text === "string" && i.font !== undefined).map(i => i.text).join("\n");
    }

    function test_requestsThroughRclone() {
        compare(Backups.setupRequest("smb", {host: "smb://nas/share"}, false), null);
        compare(Backups.setupRequest("smb", {host: " smb://nas/share ", user: "ada", password: " p "}, false),
            {kind: "smb", host: "smb://nas/share", user: "ada", password: " p ", folder: "", name: ""}, "a password keeps its spaces");
        const dav = {endpoint: "https://cloud.example.org/dav", user: "ada"};
        compare(Backups.setupRequest("webdav", dav, false), null);
        compare(Backups.setupRequest("webdav", Object.assign({password: "p"}, dav), false).plain, false);
        const plain = Object.assign({}, dav, {endpoint: "http://nas/dav", password: "p"});
        compare(Backups.setupRequest("webdav", plain, false), null, "no encryption: the person has to accept it");
        compare(Backups.setupRequest("webdav", Object.assign({plain: true}, plain), false).plain, true);
        verify(Backups.isPlain(" DAV://nas") && !Backups.isPlain("davs://nas") && !Backups.isPlain("nas"));
        compare(Backups.setupRequest("rclone", {remote: ""}, false), null);
        compare(Backups.setupRequest("rclone", {remote: "drive", folder: "a"}, false), {kind: "rclone", remote: "drive", folder: "a", name: ""});
        compare(Backups.parseClouds({ok: true, clouds: [{name: "drive", type: "drive"}, {type: "x"}, null]}), [{id: "drive", text: "drive"}]);
        compare(Backups.parseClouds({ok: false, reason: "locked"}), []);
        compare(parsed().keep, "year");
        compare(parsed({keep: "all"}).keep, "all");
        compare(parsed().rclone, false);
    }

    function test_nothingSetUp() {
        const t = make(pageComp);
        compare(t.backend.watched, ["/state/backup.json"]);
        compare(t.backend.calls.length, 1);
        compare(t.backend.calls[0].verb, "state");
        t.backend.finished("backup.state", true, stateJson({destinations: [], sheet: true, lastSuccess: 0, next: 0}));
        verify(named(t.item, "backupsEmpty"));
        compare(named(t.item, "backupsStatus"), null);
        const asked = [];
        t.item.addRequested.connect(connect => asked.push(connect));
        const first = named(t.item, "stateAction");
        verify(first, "the empty pane's button shows");
        compare(first.text, "Choose a Place…");
        first.clicked();
        button(t.item, "Use Existing Backups…").clicked();
        compare(asked, [false, true]);
        t.backend.finished("backup.state", false, '{"ok":false,"reason":"state"}');
        verify(words(t.item).indexOf("The settings of the backups cannot be read.") >= 0);
        compare(named(t.item, "backupsEmpty"), null, "an unreadable state is not an empty one");
        // Never a dead end: the settings are put aside, then the places come back with their sheet.
        compare(named(t.item, "stateAction").text, "Set Up Again…");
        verify(words(t.item).indexOf("still in their places") >= 0);
        named(t.item, "stateAction").clicked();
        const call = t.backend.calls[t.backend.calls.length - 1];
        compare([call.verb, call.args, call.tag], ["repair", [], "backup.repair.act"]);
        t.backend.finished(call.tag, false, '{"ok":false,"reason":"state"}');
        compare(asked.length, 2);
        t.backend.finished(call.tag, true, '{"ok":true}');
        compare(asked, [false, true, true]);
        t.backend.finished("backup.state", false, '{"ok":false,"reason":"program"}');
        compare(named(t.item, "stateAction"), null, "only for its own settings");
    }

    function test_damageComesFirst() {
        const t = make(pageComp);
        t.backend.finished("backup.state", true, stateJson({destinations: [place({damaged: 1}), place({id: "11112222", kind: "s3", name: "Cloud"})]}));
        compare(named(t.item, "backupsHeadline").title, "Damaged data found in “Blue disk”");
        const rows = findAll(t.item, i => i.objectName === "backupsPlace");
        compare(rows[0].subtitle, "Damaged data found");
        compare(rows[1].subtitle.indexOf("Last backup: "), 0);
        const p = make(placeComp, false, {backups: parsed({destinations: [place({damaged: 1})]})});
        p.item.openFor("0a1b2c3d");
        verify(named(p.item, "placeDamaged"));
        compare(named(p.item, "placeState").title.indexOf("Last backup: "), 0);
    }

    function test_waitsForTheSheet() {
        const t = make(pageComp);
        let asked = 0;
        t.item.sheetRequested.connect(() => asked++);
        t.backend.finished("backup.state", true, stateJson({sheet: false, destinations: [place({sheet: false, lastSuccess: 0, lastResult: "nosheet"})], lastSuccess: 0}));
        compare(findAll(t.item, i => i.objectName === "backupsPlace")[0].subtitle, "Waiting for the recovery sheet");
        const before = t.backend.calls.length;
        named(t.item, "backupsNow").clicked();
        compare(asked, 1, "Back Up Now asks for what is missing");
        compare(t.backend.calls.length, before, "rather than for a backup that nothing would make");
        t.backend.finished("backup.state", true, stateJson({sheet: false, destinations: [place(), place({id: "11112222", sheet: false})]}));
        named(t.item, "backupsNow").clicked();
        compare(t.backend.calls[t.backend.calls.length - 1].verb, "now", "the other place can have its own");
        compare(asked, 1);
        // Saved, but where it would be lost with the files.
        verify(named(t.item, "backupsSheet").subtitle.indexOf("Not saved yet") === 0);
        t.backend.finished("backup.state", true, stateJson({sheetHere: "/home/ada/Documents/sheet.txt"}));
        verify(named(t.item, "backupsSheet").subtitle.indexOf("in “Documents/sheet.txt”: it would be lost with your files") > 0);
        t.backend.finished("backup.state", true, stateJson({sheetHere: "/home/ada/Documents/sheet.txt", sheetOlder: true}));
        verify(named(t.item, "backupsSheet").subtitle.indexOf("save it again") > 0, "before it is copied elsewhere");
        verify(named(t.item, "backupsSheet").subtitle.indexOf("may not open all the backups") > 0, "another program's password is not on it");
        t.backend.finished("backup.state", true, stateJson({sheetHere: "/home/ada/Documents/sheet.txt", sheetAway: true}));
        verify(named(t.item, "backupsSheet").subtitle.indexOf("on this computer, in “Documents/sheet.txt”") > 0);
        // It may hold the only key of a place that was removed: never "delete it" alone.
        verify(named(t.item, "backupsSheet").subtitle.indexOf("copy it elsewhere before you delete it here") > 0);
        t.backend.finished("backup.state", true, stateJson({sheetAway: true, sheetOlder: true}));
        verify(named(t.item, "backupsSheet").subtitle.indexOf("save it again") > 0, "it says less than it should");
        t.backend.finished("backup.state", true, stateJson({sheetAway: true}));
        verify(named(t.item, "backupsSheet").subtitle.indexOf("Saved. Without it") === 0);
    }

    function test_whatIsNotSaved() {
        const t = make(pageComp);
        t.backend.finished("backup.state", true, stateJson({excludes: [], destinations: [place({unread: 2})]}));
        compare(named(t.item, "backupsLeftOut").valueText, "None");
        verify(findAll(t.item, i => i.objectName === "backupsPlace")[0].subtitle.endsWith("(files not read: 2)"));
        t.backend.finished("backup.state", true, stateJson({mounts: ["/home/ada/Photos", "/home/ada/Games"]}));
        compare(named(t.item, "backupsLeftOut").valueText, "3");
        compare(named(t.item, "backupsLeftOut").subtitle, "On another disk or volume, so not saved: Photos, Games");
        const e = make(exclusionsComp, false, {backups: parsed({mounts: ["/home/ada/Photos"]})});
        verify(e.item.message.indexOf("other disks and volumes inside your home folder") > 0);
        verify(e.item.message.endsWith("Not saved now: Photos."));
        const p = make(placeComp, false, {backups: parsed({destinations: [place({unread: 7, unreadNames: ["/home/ada/a", "/home/ada/b/c", "/home/ada/d", "/home/ada/e", "/home/ada/f", "/home/ada/g"]})]})});
        p.item.openFor("0a1b2c3d");
        compare(named(p.item, "placeUnread").detail, "a\nb/c\nd\ne\nf\nand 2 more");
    }

    function test_setUp() {
        const t = make(pageComp);
        t.backend.finished("backup.state", true, stateJson());
        compare(named(t.item, "backupsHeadline").title.indexOf("Last backup: "), 0);
        verify(named(t.item, "backupsHeadline").subtitle.indexOf("Next backup: ") === 0);
        const rows = findAll(t.item, i => i.objectName === "backupsPlace");
        compare(rows.map(r => r.title), ["Blue disk", "Cloud"]);
        const opened = [];
        t.item.placeRequested.connect(id => opened.push(id));
        rows[1].clicked();
        compare(opened, ["11112222"]);
        named(t.item, "backupsNow").clicked();
        compare(t.backend.calls[1], {verb: "now", args: [], request: {}, tag: "backup.act"});
        t.backend.finished("backup.act", false, '{"ok":false,"reason":"unit"}');
        verify(t.item.problem !== "", "a refusal is said");
        compare(t.backend.calls[2].verb, "state", "every change is followed by a new reading");
        named(t.item, "backupsPause").clicked();
        compare(t.backend.calls[3].request, {pauseHours: 24});
        compare(t.item.problem, "");
        t.backend.finished("backup.state", true, stateJson({pausedUntil: Date.now() + 5 * testCase.hour}));
        compare(named(t.item, "backupsPause").text, "Resume");
        named(t.item, "backupsPause").clicked();
        compare(t.backend.calls[4].request, {pauseHours: 0});
        const sw = named(t.item, "backupsAutomatic");
        verify(sw.checked);
        sw.click();
        compare(t.backend.calls[5].request, {automatic: false});
        const before = t.backend.calls.length;
        t.backend.fileChanged("/state/other.json");
        t.backend.fileChanged("/state/backup.json");
        compare(t.backend.calls.length, before + 1);
        // On the disk of the files only: said under the list.
        t.backend.finished("backup.state", true, stateJson({destinations: [place({sameDisk: true})], sheet: false}));
        verify(words(t.item).indexOf("on the same disk as your files") >= 0);
        compare(named(t.item, "backupsHeadline").subtitle, "Automatic backups start once the recovery sheet is saved.");
    }

    function test_lastRestore() {
        const t = make(pageComp);
        const row = () => findAll(t.item, i => i.title === "Restore…")[0];
        const show = extra => t.backend.finished("backup.state", true, stateJson({lastRestore: Object.assign({time: Date.now(), mode: "place", folder: "", replaced: 0, reason: ""}, extra)}));
        show({});
        verify(row().subtitle.startsWith("Last restore: "));
        compare(named(t.item, "backupsMissed"), null);
        show({folder: "/home/ada/Replaced by a restore (2026-12-26 10.00)", replaced: 4});
        verify(row().subtitle.indexOf("replaced are in “Replaced by a restore (2026-12-26 10.00)”") > 0);
        show({reason: "interrupted", folder: "/home/ada/Replaced by a restore (2026-12-26 10.00)"});
        verify(row().subtitle.startsWith("The last restore did not finish. The computer or the program stopped"));
        verify(row().subtitle.indexOf("are in “Replaced by a restore") > 0, "where the replaced files are is said whatever happened");
        show({missed: 3, missedNames: ["Music", 7, "D/<b>film</b>"]});
        const missed = named(t.item, "backupsMissed");
        compare(missed.title, "3 items did not come back");
        verify(missed.subtitle.indexOf("film") < 0);
        button(missed, "Show").clicked();
        verify(missed.subtitle.endsWith("\nMusic\nD/<b>film</b>\nand 1 more"));
        t.backend.finished("backup.state", true, stateJson({running: true, lastRestore: {time: 5, missed: 3}}));
        compare(named(t.item, "backupsMissed"), null, "nothing of the last one while another one runs");
    }

    function test_running() {
        const t = make(pageComp);
        t.backend.finished("backup.state", true, stateJson({running: true, progress: {operation: "backup", phase: "backup", name: "Blue disk", fraction: 0.426}}));
        compare(named(t.item, "backupsHeadline").title, "Backing up");
        compare(named(t.item, "backupsHeadline").subtitle, "42%");
        t.backend.finished("backup.state", true, stateJson({running: true, progress: {operation: "backup", phase: "backup", name: "Blue disk", fraction: 0.05, done: 4e9, total: 8e10}}));
        compare(named(t.item, "backupsHeadline").subtitle, "5%: " + t.item.words.size(4e9) + " of " + t.item.words.size(8e10));
        named(t.item, "backupsNow").clicked();
        compare(t.backend.calls[1].verb, "stop");
        t.backend.finished("backup.state", true, stateJson({running: true, progress: {operation: "backup", phase: "copy", name: "Cloud", fraction: -1}}));
        compare(named(t.item, "backupsHeadline").subtitle, "Copying to “Cloud”");
    }

    function test_noReasonWithoutWords() {
        // Each reason of the program that Settings can meet has its own sentence (docs/specs/backup.md).
        const t = make(pageComp);
        const unknown = t.item.words.reason("?");
        for (const code of ["absent", "missing", "other", "none", "needsKey", "key", "vault", "sheet", "nosheet", "othersheet", "offline", "login", "hostkey", "metered", "battery", "full", "readonly",
                "busy", "occupied", "already", "outside", "homefull", "onplace", "plain", "interrupted", "stopped", "timeout", "program", "state", "address", "bucket", "user", "port", "folder", "share", "certificate", "rclone", "locked", "cloud"])
            verify(t.item.words.reason(code) !== unknown, code);
        verify(t.item.words.reason("vault").indexOf("Use Existing Backups…") > 0, "a Vault that lost its key: the way out");
        // A full place: only what can help there.
        const full = (extra, keep) => t.item.words.placeReason("full", place(extra), keep);
        verify(full({}, "all").indexOf("keep the backups for less time") > 0);
        verify(full({}, "year").indexOf("less time") < 0, "one year is the least");
        verify(full({others: 12}, "all").indexOf("less time") < 0);
        verify(full({others: 12}, "all").indexOf(": 12. They are never removed") > 0);
        compare(t.item.words.placeReason("offline", place({others: 12}), "all"), t.item.words.reason("offline"));
    }

    function test_addAPlace() {
        const t = make(addComp);
        const sheet = t.item;
        const added = [];
        sheet.added.connect(saved => added.push(saved));
        sheet.openFor(false);
        verify(!sheet.confirmEnabled);
        sheet.kind = "s3";
        sheet.form.endpointField.text = "https://s3.example.com";
        sheet.form.bucketField.text = "files";
        sheet.form.accessKeyField.text = "AK";
        sheet.form.secretKeyField.text = "very secret";
        compare(sheet.form.secretKeyField.echoMode, TextInput.Password);
        verify(sheet.confirmEnabled);
        sheet.confirm();
        compare(t.backend.calls[0].verb, "setup");
        compare(t.backend.calls[0].args, [], "nothing on the command line");
        compare(t.backend.calls[0].request.secretKey, "very secret");
        compare(sheet.form.secretKeyField.text, "", "emptied once it went");
        verify(sheet.shown);
        t.backend.finished(sheet.tag, false, '{"ok":false,"reason":"login"}');
        verify(sheet.errorText !== "");
        compare(sheet.form.endpointField.text, "https://s3.example.com", "what is not secret stays, to be corrected");
        t.backend.finished(sheet.tag, true, '{"ok":true,"id":"0a1b2c3d","sheet":false}');
        verify(!sheet.shown);
        compare(added, [false]);
        // Without encryption: said, accepted for this address only.
        sheet.openFor(false);
        sheet.kind = "s3";
        sheet.form.endpointField.text = "http://nas:9000";
        sheet.form.bucketField.text = "files";
        sheet.form.accessKeyField.text = "AK";
        sheet.form.secretKeyField.text = "s";
        verify(!sheet.confirmEnabled);
        sheet.form.plainSwitch.checked = true;
        verify(sheet.confirmEnabled);
        sheet.form.endpointField.text = "http://nas:9001";
        verify(!sheet.confirmEnabled);
        sheet.kind = "folder";
        // A folder that holds backups of another key: the key is asked for in the same sheet.
        sheet.openFor(false);
        compare(sheet.form.endpointField.text, "");
        sheet.folderPath = "/run/media/ada/Blue";
        sheet.confirm();
        t.backend.finished(sheet.tag, false, '{"ok":false,"reason":"needsKey"}');
        verify(sheet.connect);
        verify(!sheet.confirmEnabled);
        compare(sheet.form.keyField.echoMode, TextInput.Password, "it may be a password of the person's own");
        sheet.form.showKeyBox.checked = true;
        compare(sheet.form.keyField.echoMode, TextInput.Normal, "shown on demand: it is copied from a paper");
        verify(sheet.form.keyField.inputMethodHints & Qt.ImhSensitiveData);
        sheet.form.keyField.text = "abcde";
        sheet.confirm();
        compare(t.backend.calls[2].request, {kind: "folder", path: "/run/media/ada/Blue", name: "", connect: true, key: "abcde"});
        t.backend.finished(sheet.tag, false, '{"ok":false,"reason":"key"}');
        compare(sheet.form.keyField.text, "abcde", "refused: it stays, to be corrected");
        sheet.cancel();
        compare(sheet.form.keyField.text, "", "Cancel empties it");
        compare(sheet.form.keyField.echoMode, TextInput.Password, "and hides the next one");
    }

    function test_placesThroughRclone() {
        const t = make(addComp);
        const sheet = t.item;
        sheet.openFor(false);
        // Without rclone: what is missing, and how to get it.
        const setups = [];
        sheet.setupRequested.connect(id => setups.push(id));
        sheet.pickKind("smb");
        sheet.form.shareField.text = "smb://nas/share";
        sheet.form.userField.text = "ada";
        verify(named(sheet, "backupNeedsRclone") !== null);
        verify(!sheet.confirmEnabled);
        verify(!findAll(sheet, i => i === sheet.form.shareField).length, "no field to fill in for nothing");
        button(sheet, "Install rclone…").clicked();
        compare(setups, ["rclone-setup"]);
        verify(!sheet.shown);

        sheet.hasRclone = true;
        sheet.openFor(false);
        sheet.pickKind("smb");
        verify(named(sheet, "backupNeedsRclone") === null);
        sheet.form.shareField.text = "smb://nas/share";
        sheet.form.userField.text = "ada";
        sheet.form.passwordField.text = "very secret";
        compare(sheet.form.passwordField.echoMode, TextInput.Password);
        sheet.confirm();
        compare(t.backend.calls[0].args, [], "nothing on the command line");
        compare(t.backend.calls[0].request, {kind: "smb", host: "smb://nas/share", user: "ada", password: "very secret", folder: "", name: ""});
        compare(sheet.form.passwordField.text, "", "emptied once it went");
        t.backend.finished(sheet.tag, false, '{"ok":false,"reason":"share"}');
        verify(sheet.errorText !== "");
        sheet.form.passwordField.text = "very secret";
        sheet.cancel();
        compare(sheet.form.passwordField.text, "", "Cancel empties it");

        // An address without encryption waits for the person's word.
        sheet.openFor(false);
        sheet.pickKind("webdav");
        sheet.form.urlField.text = "http://nas/dav";
        sheet.form.userField.text = "ada";
        sheet.form.passwordField.text = "p";
        verify(!sheet.confirmEnabled);
        verify(words(sheet).indexOf("isn’t encrypted") >= 0);
        sheet.form.plainSwitch.checked = true;
        verify(sheet.confirmEnabled);
        sheet.form.urlField.text = "https://nas/dav";
        verify(words(sheet).indexOf("isn’t encrypted") < 0);
        verify(sheet.confirmEnabled);
        sheet.cancel();
        sheet.openFor(false);
        verify(!sheet.form.plainSwitch.checked, "said once, for one address");

        // The clouds of the person's own rclone.
        sheet.pickKind("rclone");
        compare(t.backend.calls[1].verb, "clouds");
        verify(!sheet.confirmEnabled);
        t.backend.finished(sheet.cloudsTag, true, '{"ok":true,"clouds":[]}');
        verify(named(sheet, "backupNoCloud") !== null);
        sheet.cancel();
        sheet.openFor(false);
        sheet.pickKind("rclone");
        t.backend.finished(sheet.cloudsTag, true, '{"ok":true,"clouds":[{"name":"drive","type":"drive"},{"name":"One","type":"onedrive"}]}');
        verify(named(sheet, "backupNoCloud") === null);
        compare(sheet.request.remote, "drive");
        named(sheet, "backupCloud").picked("One");
        compare(sheet.request.remote, "One");
        sheet.cancel();
        sheet.openFor(false);
        sheet.pickKind("rclone");
        t.backend.finished(sheet.cloudsTag, false, '{"ok":false,"reason":"locked"}');
        verify(sheet.errorText.indexOf("rclone") >= 0);
        verify(!sheet.confirmEnabled);
    }

    function test_whatIsKept() {
        const t = make(pageComp);
        t.backend.finished("backup.state", true, stateJson());
        const keep = named(t.item, "backupsKeep");
        compare(keep.value, "year");
        keep.picked("all");
        const call = t.backend.calls[t.backend.calls.length - 1];
        compare(call.verb, "set");
        compare(call.request, {keep: "all"});
        t.backend.finished("backup.act", true, '{"ok":true}');
        t.backend.finished("backup.state", true, stateJson({keep: "all"}));
        compare(keep.value, "all");
        // From everything to one year: asked first.
        let asked = 0;
        t.item.keepYearRequested.connect(() => asked++);
        const before = t.backend.calls.length;
        keep.picked("year");
        compare(asked, 1);
        compare(t.backend.calls.length, before);
        compare(keep.value, "all", "until the person says it");
    }

    function test_whatOneYearRemoves() {
        const t = make(keepYearComp);
        const s = t.item;
        s.openSheet();
        compare(t.backend.calls[0], {verb: "older", args: [], request: {}, tag: s.tag});
        verify(!s.confirmEnabled, "not before the number");
        t.backend.finished(s.tag, true, '{"ok":true,"count":214,"unknown":["Cloud"]}');
        verify(s.message.indexOf("for good: 214.") > 0);
        verify(s.message.indexOf("cannot be read now: Cloud.") > 0);
        verify(s.returnCancels);
        s.cancel();
        compare(t.backend.calls.length, 1, "Cancel changes nothing");
        s.openSheet();
        verify(!s.confirmEnabled);
        t.backend.finished(s.tag, false, "");
        verify(s.message.indexOf("could not be counted") > 0);
        s.confirm();
        compare(t.backend.calls[2], {verb: "set", args: [], request: {keep: "year"}, tag: "backup.act"});
        verify(!s.shown);
        s.openSheet();
        t.backend.finished(s.tag, true, '{"ok":true,"count":0,"unknown":[]}');
        verify(s.message.indexOf("No backup is old enough") === 0);
        s.cancel();
    }

    function test_recoverySheet() {
        const t = make(recoveryComp);
        t.item.openSheet();
        t.item.saveTo("/home/ada/sheet.txt");
        compare(t.backend.calls[0].args, ["/home/ada/sheet.txt"]);
        t.backend.finished(t.item.tag, true, '{"ok":true,"sameDisk":true}');
        verify(t.item.shown, "on the same disk: it says to move it");
        verify(t.item.message.indexOf("/home/ada/sheet.txt") >= 0);
        t.item.confirm();
        verify(!t.item.shown);
        t.item.openSheet();
        t.item.saveTo("/run/media/ada/Blue/sheet.txt");
        t.backend.finished(t.item.tag, false, '{"ok":false,"reason":"onplace"}');
        verify(t.item.shown && t.item.errorText.indexOf("lost with them") > 0, "not on the backup disk: another one can be chosen");
        // A file that holds other keys: refused by the program, another name is proposed.
        const first = t.item.suggestion();
        verify(/^Grassfield recovery sheet \(\d{4}-\d\d-\d\d\)\.txt$/.test(first), first);
        t.item.saveTo("/run/media/ada/Key/sheet.txt");
        t.backend.finished(t.item.tag, false, '{"ok":false,"reason":"othersheet"}');
        verify(t.item.shown && t.item.errorText.indexOf("Choose another name") > 0);
        compare(t.item.suggestion(), first.replace(".txt", " 2.txt"));
        t.item.saveTo("/run/media/ada/Key/sheet.txt");
        t.backend.finished(t.item.tag, true, '{"ok":true,"sameDisk":false}');
        verify(!t.item.shown);
        verify(t.item.message.indexOf("server") < 0);
        t.item.backups = parsed({host: "moss"});
        verify(t.item.message.indexOf("keep its password or its keys too") > 0, "the key alone does not open a server");
        t.item.openSheet();
        verify(t.item.suggestion().indexOf("Grassfield recovery sheet (moss 20") === 0);
        t.item.cancel();
    }

    function test_place() {
        const state = parsed({destinations: [place({unread: 3, damaged: 1, sheet: false})]});
        const t = make(placeComp, false, {backups: state});
        t.item.openFor("0a1b2c3d");
        compare(t.item.title, "Blue disk");
        verify(words(t.item).indexOf("3 files could not be read") >= 0);
        verify(words(t.item).indexOf("damaged") >= 0);
        verify(named(t.item, "placeLast"), "how old the last backup is, whatever happened since");
        compare(named(t.item, "placeState").title, "Waiting for the recovery sheet");
        const removed = [];
        t.item.removeRequested.connect(p => removed.push(p.id));
        button(t.item, "Remove…").clicked();
        compare(removed, ["0a1b2c3d"]);
        const r = make(removeComp);
        r.item.openFor(state.places[0]);
        verify(r.item.message.indexOf("never saved") >= 0, "without a sheet, its backups cannot be opened again");
        verify(r.item.returnCancels);
        const older = Backups.parseState(Backups.parseAnswer(true, stateJson({destinations: [place({sheetOlder: true})]}))).places[0];
        r.item.openFor(older);
        verify(r.item.message.indexOf("may not open them") >= 0, "the sheet was saved before: another program's password is not on it");
        r.item.openFor(state.places[0]);
        r.item.confirm();
        compare(r.backend.calls[0], {verb: "remove", args: ["0a1b2c3d"], request: {}, tag: "backup.act"});
    }

    function test_exclusions() {
        const t = make(exclusionsComp, false, {backups: parsed()});
        t.item.openSheet();
        compare(findAll(t.item, i => i.symbol === "folder").map(r => r.title), ["Videos"]);
        button(t.item, "Remove").clicked();
        compare(t.backend.calls[0].request, {excludes: []});
        t.backend.finished(t.item.tag, false, '{"ok":false,"reason":"outside"}');
        compare(t.item.errorText, "Choose a folder inside your home folder.");
    }

    function test_restore() {
        const t = make(restoreComp, false, {backups: parsed({destinations: [place({presence: "absent"}), place({id: "11112222", name: "Cloud", presence: ""})]})});
        t.item.openSheet();
        compare(t.backend.calls[0], {verb: "snapshots", args: ["11112222"], request: {}, tag: "backup.snapshots"}, "a disk that is not there is not offered");
        verify(!t.item.confirmEnabled);
        t.backend.finished("backup.snapshots", true, '{"ok":true,"snapshots":[{"id":"bbbbbbbb","time":1766000000000},{"id":"aaaaaaaa","time":1765000000000}]}');
        compare(t.item.backupId, "bbbbbbbb", "the newest");
        verify(!t.item.inPlace, "a new folder is the default");
        t.item.confirm();
        compare(t.backend.calls[1].request, {destination: "11112222", snapshot: "bbbbbbbb", mode: "new", items: []});
        t.backend.finished(t.item.tag, true, '{"ok":true}');
        verify(!t.item.shown);
        t.item.openSheet();
        t.backend.finished("backup.snapshots", false, '{"ok":false,"reason":"offline"}');
        verify(t.item.errorText !== "");
        verify(!t.item.confirmEnabled);
        t.item.cancel();
        // Two computers: the person says which.
        t.item.openSheet();
        t.backend.finished("backup.snapshots", true, '{"ok":true,"snapshots":[{"id":"bbbbbbbb","time":1766000000000,"own":true},{"id":"aaaaaaaa","time":1765000000000,"host":"moss"}]}');
        compare(t.item.backupId, "");
        verify(!t.item.confirmEnabled);
        verify(t.item.message.indexOf("Several computers") === 0);
        const picker = named(t.item, "backupPicker");
        compare(picker.model[0].text, "Choose…");
        picker.picked("aaaaaaaa");
        verify(t.item.confirmEnabled);
        compare(picker.model.map(m => m.id), ["bbbbbbbb", "aaaaaaaa"]);
        compare(picker.value, "aaaaaaaa");
        t.item.inPlace = true;
        verify(words(t.item).indexOf("Close your apps first") > 0);
    }

    function test_devSession() {
        const t = make(pageComp, true);
        t.backend.finished("backup.state", true, stateJson());
        named(t.item, "backupsNow").clicked();
        compare(t.backend.calls.length, 1, "only the reading");
        const a = make(addComp, true);
        a.item.openFor(false);
        a.item.folderPath = "/x";
        a.item.confirm();
        compare(a.backend.calls.length, 0);
        compare(a.item.errorText, "Not applied in a dev session.");
    }
}
