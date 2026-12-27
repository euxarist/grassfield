import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/settings/qml/Backups.js" as Backups
import "../../apps/settings/qml/Snapshots.js" as Snapshots
import "../../apps/settings/qml" as SettingsQml

// Settings > General > Backups > System Snapshots… (owner decision Q-130, ADR-0105, docs/specs/backup.md): the pure rules
// (Snapshots.js: the root helper's answer), then the row, the two sheets and the note of a computer that runs from a snapshot, over
// a fake backend: nothing asked before a button, one start at a time, a closed password dialog that says nothing, a dev session.
TestCase {
    id: testCase
    name: "SettingsSnapshots"
    width: 700
    height: 900
    visible: true
    when: windowShown

    function answerJson(extra) {
        return JSON.stringify(Object.assign({ok: true, starter: "systemd-boot", startable: [12, 9], snapshots: {root: [{number: 0, date: "", description: "current"},
                    {number: 9, date: "2026-12-20 08:00:00", description: "4.5.0"}, {number: 11, date: "2026-12-24 10:30:00", description: "Grassfield Settings"},
                    {number: 12, date: "2026-12-26 20:02:06", description: "by hand"}]}}, extra || {}));
    }

    function parsed(extra) {
        return Snapshots.parse(Backups.parseAnswer(true, answerJson(extra)));
    }

    function test_answers() {
        const s = parsed();
        compare(s.list.map(i => i.number), [12, 11, 9], "newest first, without the running system");
        compare(s.list.map(i => i.startable), [true, false, true]);
        compare(s.list.map(i => i.origin.kind), ["other", "settings", "update"]);
        compare(s.list[0].time, Date.UTC(2026, 11, 26, 20, 2, 6), "snapper's date is UTC");
        compare(s.starter, "systemd-boot");
        compare(s.made, 0);
        compare(parsed({made: 12}).made, 12);
        compare(s.armed, 0);
        compare(parsed({armed: 12}).armed, 12);
        compare(parsed({armed: "12"}).armed, 0);
        verify(!parsed({starter: "limine"}).list[0].startable, "only systemd-boot starts one from here");
        compare(parsed({starter: "grub"}).starter, "");
        verify(!parsed({startable: ["12", 12.5]}).list[0].startable);
        for (const bad of [{ok: false}, {snapshots: null}, {snapshots: {home: []}}, {snapshots: []}])
            compare(parsed(bad), null);
        compare(parsed({snapshots: {root: [{number: "3"}, {number: -1}, null, {number: 4}]}}).list, [{number: 4, time: 0, origin: {kind: "other", detail: ""}, startable: false}]);
        compare(Snapshots.origin("4.6.0-rc.1").detail, "4.6.0-rc.1");
        compare(Snapshots.origin("a\nb\u202ec").detail, "a b c", "one line, in its own order");
        compare(Snapshots.origin("x".repeat(500)).detail.length, 120);
        compare(Snapshots.timeOf("yesterday"), 0);
    }

    Component {
        id: fakeBackend
        QtObject {
            property bool devSession: false
            property bool backupTool: true
            property bool snapshotTool: true
            property int runningSnapshot: 0
            property string grassfieldStateDir: "/state"
            property var pendingActions: ({})
            property var calls: []
            signal finished(string tag, bool ok, string output)
            signal failed(string tag, string reason)
            signal failureDetail(string tag, string detail)
            signal fileChanged(string path)
            signal suppressed(string what)
            function backup(verb: string, args: var, request: var, tag: string): bool {
                return true;
            }
            function snapshots(verb: string, number: int, tag: string): bool {
                calls = calls.concat([[verb, number]]);
                pendingActions = {[tag]: verb};
                return true;
            }
            function answer(tag: string, ok: bool, text: string): void {
                pendingActions = {};
                finished(tag, ok, text);
            }
            function watch(path: string): bool {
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
        id: listComp
        SettingsQml.SnapshotsSheet {}
    }
    Component {
        id: startComp
        SettingsQml.StartSnapshotSheet {}
    }
    SignalSpy {
        id: spy
    }

    function sheet(component, properties) {
        const backend = createTemporaryObject(fakeBackend, testCase, properties || {});
        const system = createTemporaryObject(serviceComp, testCase, {backend: backend});
        return {backend: backend, system: system, item: createTemporaryObject(component, testCase, Object.assign({system: system, width: testCase.width, height: testCase.height}, component === pageComp ? {backend: backend} : {}))};
    }

    function rows(root, name) {
        const out = [];
        const walk = i => {
            if (i.objectName === name && i.visible)
                out.push(i);
            for (const c of i.children)
                walk(c);
        };
        walk(root);
        return out;
    }

    function test_page() {
        const s = sheet(pageComp);
        tryVerify(() => rows(s.item, "backupsSnapshots").length === 1);
        compare(rows(s.item, "runningSnapshot").length, 0);
        const none = sheet(pageComp, {snapshotTool: false, runningSnapshot: 12});
        compare(rows(none.item, "backupsSnapshots").length, 0, "nothing where Omarchy makes none");
        const note = rows(none.item, "runningSnapshot")[0];
        verify(note !== undefined, "the computer runs from a snapshot");
        spy.target = none.item;
        spy.signalName = "setupRequested";
        spy.clear();
        note.actionTriggered();
        compare(spy.signalArguments[0][0], "snapshot-restore");
    }

    function test_list() {
        const s = sheet(listComp, {runningSnapshot: 9});
        s.item.openSheet();
        compare(s.backend.calls, [], "the password is asked for by a button only");
        rows(s.item, "snapshotsShow")[0].clicked();
        compare(s.backend.calls, [["list", 0]]);
        verify(!rows(s.item, "snapshotsCreate")[0].enabled, "one at a time");
        s.backend.answer("snapshots.act", false, '{"ok":false,"reason":"cancelled"}');
        compare(s.item.errorText, "", "a closed dialog is no error");
        rows(s.item, "snapshotsShow")[0].clicked();
        s.backend.answer("snapshots.act", false, '{"ok":false,"reason":"denied"}');
        verify(s.item.errorText !== "");
        rows(s.item, "snapshotsShow")[0].clicked();
        compare(s.item.errorText, "");
        s.backend.answer("snapshots.act", true, answerJson());
        tryVerify(() => rows(s.item, "snapshotRow").length === 3);
        compare(rows(s.item, "snapshotsShow").length, 0);
        const starts = rows(s.item, "snapshotStart");
        compare(starts.length, 1, "not the one it runs from, nor one without a start-up entry");
        spy.target = s.item;
        spy.signalName = "startRequested";
        spy.clear();
        starts[0].clicked();
        compare(spy.count, 1);
        compare(spy.signalArguments[0][0].number, 12);
        tryVerify(() => !s.item.shown);
    }

    // A start that was prepared, and the computer did not restart: it can be taken back.
    function test_cancel() {
        const s = sheet(listComp);
        s.item.openSheet();
        rows(s.item, "snapshotsShow")[0].clicked();
        s.backend.answer("snapshots.act", true, answerJson({armed: 12}));
        tryVerify(() => rows(s.item, "snapshotRow").length === 3);
        compare(rows(s.item, "snapshotRow").map(r => r.valueText !== ""), [true, false, false]);
        compare(rows(s.item, "snapshotStart").length, 1, "the other one can still be chosen instead");
        const cancel = rows(s.item, "snapshotCancel");
        compare(cancel.length, 1);
        cancel[0].clicked();
        compare(s.backend.calls[1], ["cancel", 0]);
        s.backend.answer("snapshots.act", false, '{"ok":false,"reason":"cancelled"}');
        compare(rows(s.item, "snapshotCancel").length, 1);
        rows(s.item, "snapshotCancel")[0].clicked();
        s.backend.answer("snapshots.act", true, '{"ok":true,"armed":0}');
        compare(rows(s.item, "snapshotCancel").length, 0);
        compare(rows(s.item, "snapshotStart").length, 2);
        compare(s.item.errorText, "");
    }

    function test_create() {
        const s = sheet(listComp);
        s.item.openSheet();
        rows(s.item, "snapshotsCreate")[0].clicked();
        compare(s.backend.calls, [["create", 0]]);
        verify(s.item.creating);
        s.backend.answer("snapshots.act", true, answerJson({starter: "limine", made: 12}));
        verify(!s.item.creating);
        tryVerify(() => rows(s.item, "snapshotRow").length === 3, 1000, "the answer holds the new list");
        compare(rows(s.item, "snapshotStart").length, 0, "Limine's own menu chooses");
        rows(s.item, "snapshotsCreate")[0].clicked();
        s.backend.answer("snapshots.act", false, '{"ok":false,"reason":"snapper"}');
        const failed = s.item.errorText;
        verify(failed !== "");
        compare(rows(s.item, "snapshotRow").length, 3, "the list stays");
        rows(s.item, "snapshotsCreate")[0].clicked();
        s.backend.answer("snapshots.act", false, '{"ok":false,"reason":"software"}');
        verify(s.item.errorText !== "" && s.item.errorText !== failed, "software is being installed: its own words");
        verify(s.item.errorText.indexOf("grassland doctor") >= 0, "and what to type when a lock was left");
    }

    function test_start() {
        const s = sheet(startComp);
        spy.target = s.item;
        spy.signalName = "armed";
        spy.clear();
        s.item.openFor(parsed().list[0]);
        compare(s.item.confirmHandler(), false, "it waits for the answer");
        compare(s.backend.calls, [["boot", 12]]);
        verify(s.item.holdInput);
        s.backend.answer("snapshots.boot.act", false, '{"ok":false,"reason":"entry"}');
        compare(spy.count, 0);
        verify(s.item.errorText !== "");
        verify(s.item.shown);
        s.item.confirmHandler();
        s.backend.answer("snapshots.boot.act", true, '{"ok":true,"armed":12}');
        compare(spy.count, 1, "only then does the computer restart");
        tryVerify(() => !s.item.shown);
    }

    function test_devSession() {
        const s = sheet(startComp, {devSession: true});
        s.item.openFor(parsed().list[0]);
        verify(String(s.item.confirmHandler()) !== "false", "says that nothing was done");
        compare(s.backend.calls, []);
    }
}
