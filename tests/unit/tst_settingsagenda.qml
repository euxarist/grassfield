import QtQuick
import QtTest
import "../../apps/settings/qml/Agenda.js" as Agenda
import "../../apps/settings/qml" as SettingsQml

// Settings > Agenda (ADR-0113, docs/specs/agenda.md): the pure rules (Agenda.js: the answers, the requests), then the pane and its sheets over
// a fake backend: no account, accounts in each state, a calendar shown and hidden, an account added, given its password again, removed; the
// keyboard kept where it is; what is secret emptied from the fields; and nothing in a dev session.
TestCase {
    id: testCase
    name: "SettingsAgenda"
    width: 700
    height: 900
    visible: true
    when: windowShown

    function account(extra) {
        return Object.assign({id: "a1", kind: "caldav", name: "Work", host: "cloud.example.org", user: "ada", state: "ok", read: Date.now() - 3600000,
            calendars: [{id: "c1", name: "Meetings", shown: true}, {id: "c2", name: "Birthdays", shown: false}]}, extra || {});
    }

    function answer(list, extra) {
        return JSON.stringify(Object.assign({accounts: list}, extra || {}));
    }

    function test_answers() {
        compare(Agenda.parseAnswer("nope"), null);
        compare(Agenda.parseAnswer("[1]"), null);
        compare(Agenda.whyNot(null), "failed");
        compare(Agenda.whyNot({ok: false, why: "known"}), "known");
        compare(Agenda.whyNot({ok: false, reason: "program"}), "program", "said by Settings itself");
        compare(Agenda.whyNot({ok: false}), "failed");
        compare(Agenda.whyNot({accounts: []}), "");
        compare(Agenda.parseAccounts({ok: true}), null);
        const list = Agenda.parseAccounts({accounts: [account(), account({id: "../x"}), account({kind: "tape"}), null, account({state: "?", read: "x", calendars: [{id: "C"}, null]})]});
        compare(list.length, 2, "malformed accounts dropped");
        compare([list[1].state, list[1].read, list[1].calendars.length], ["never", 0, 0]);
        compare(Agenda.parseAccounts({accounts: [account({name: "x".repeat(5000)})]})[0].name.length, 254);
        const hidden = Agenda.withShown(list, "a1", "c1", false);
        compare(hidden[0].calendars[0].shown, false);
        compare(list[0].calendars[0].shown, true, "a copy");
    }

    function test_requests() {
        compare(Agenda.addRequest("google", {secret: ""}), null);
        compare(Agenda.addRequest("google", {secret: " https://x/a.ics\n", name: " Home "}), {kind: "address", address: "https://x/a.ics", name: "Home"});
        compare(Agenda.addRequest("icloud", {address: "https://elsewhere", user: "ada@example.org", password: " p "}),
            {kind: "caldav", address: "https://caldav.icloud.com/", user: "ada@example.org", password: " p ", name: ""}, "one server, and a password keeps its spaces");
        compare(Agenda.addRequest("nextcloud", {user: "ada", password: "p"}), null, "which server?");
        compare(Agenda.addRequest("server", {address: "dav.example.org", user: "ada", password: "p"}).address, "dav.example.org");
        compare(Agenda.addRequest("file", {path: ""}), null);
        compare(Agenda.addRequest("file", {path: "/home/ada/a b.ics"}), {kind: "file", address: "/home/ada/a b.ics", name: ""});
        compare(Agenda.addRequest("tape", {}), null);
        compare(Agenda.againRequest({id: "a1", kind: "caldav"}, {password: "p"}), {id: "a1", password: "p"});
        compare(Agenda.againRequest({id: "a1", kind: "address"}, {secret: "https://x", password: "p"}), {id: "a1", address: "https://x"});
        compare(Agenda.againRequest({id: "a1", kind: "file"}, {secret: "x", password: "p"}), null);
        compare(Agenda.pathOf("file:///home/ada/a%20b.ics"), "/home/ada/a b.ics");
        compare(Agenda.pathOf("https://x/a.ics"), "");
    }

    Component {
        id: fakeBackend
        QtObject {
            property bool devSession: false
            property bool agendaTool: true
            property string grassfieldStateDir: "/state"
            property var pendingActions: ({})
            property var calls: []
            property var watched: []
            signal finished(string tag, bool ok, string output)
            signal failed(string tag, string reason)
            signal failureDetail(string tag, string detail)
            signal fileChanged(string path)
            signal suppressed(string what)
            function agenda(verb: string, args: var, request: var, tag: string): bool {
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
        SettingsQml.AgendaPage {}
    }
    Component {
        id: addComp
        SettingsQml.AddAgendaAccountSheet {}
    }
    Component {
        id: removeComp
        SettingsQml.RemoveAgendaAccountSheet {}
    }

    function make(comp, backendProps) {
        const backend = createTemporaryObject(fakeBackend, testCase, backendProps || {});
        const system = createTemporaryObject(serviceComp, testCase, {backend: backend});
        const all = {width: testCase.width, height: testCase.height, system: system};
        if (comp === pageComp)
            all.backend = backend;
        const item = createTemporaryObject(comp, testCase, all);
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
    function named(item, name) {
        return findAll(item, i => i.objectName === name)[0] ?? null;
    }
    function all(item, name) {
        return findAll(item, i => i.objectName === name);
    }
    function boxOf(row) {
        return findAll(row, i => i.checked !== undefined && i.toggled !== undefined && i !== row)[0];
    }
    function verbs(t) {
        return t.backend.calls.map(c => [c.verb].concat(c.args).join(" "));
    }

    function test_noAccount() {
        const t = make(pageComp);
        compare(t.backend.watched, ["/state/agenda/accounts.json"]);
        compare(verbs(t), ["accounts"], "nothing else is asked, and nothing of the network");
        compare(named(t.item, "agendaEmpty"), null, "not before the answer");
        t.backend.finished("agenda.accounts", true, answer([]));
        verify(named(t.item, "agendaEmpty"));
        compare(named(t.item, "agendaRefresh"), null);
        const asked = [];
        t.item.secretRequested.connect(a => asked.push(a));
        named(t.item, "stateAction").clicked();
        compare(asked, [null]);
        t.backend.fileChanged("/state/agenda/accounts.json");
        t.backend.fileChanged("/state/other.json");
        compare(verbs(t), ["accounts", "accounts"]);
    }

    function test_notInstalled() {
        const t = make(pageComp, {agendaTool: false});
        compare(t.backend.calls, []);
        compare(named(t.item, "agendaUnavailable").detail, "The program that reads calendars isn’t installed.");
    }

    function test_states_data() {
        return [
            {tag: "ok", with: {}, begins: "Last read: ", button: ""},
            {tag: "never", with: {state: "never", read: 0}, begins: "Never read", button: ""},
            {tag: "refused", with: {state: "refused"}, begins: "The password is refused. Last read: ", button: "Enter the Password…"},
            {tag: "withdrawn", with: {state: "refused", kind: "address"}, begins: "This address does not open the calendar any more. ", button: "Enter the Address…"},
            {tag: "unreachable", with: {state: "unreachable", read: 0}, begins: "Cannot be reached. Never read", button: ""},
            {tag: "unreadable", with: {state: "unreadable"}, begins: "Too large or too damaged to be read. Last read", button: ""},
            {tag: "no file", with: {state: "unreachable", kind: "file", host: "", user: ""}, begins: "The file cannot be read. ", button: ""},
            {tag: "locked", with: {state: "locked"}, begins: "The Vault is locked: refresh to unlock it. ", button: ""}
        ];
    }

    function test_states(data) {
        const t = make(pageComp);
        t.backend.finished("agenda.accounts", true, answer([account(data.with)]));
        const row = named(t.item, "agendaStatus");
        verify(row.subtitle.indexOf(data.begins) === 0, row.subtitle);
        compare(row.title, data.with.kind === "file" ? "File on this computer" : "ada on cloud.example.org");
        const again = named(t.item, "agendaAgain");
        compare(again?.text ?? "", data.button);
        if (again) {
            compare(again.Accessible.name, data.button + ", Work");
            const asked = [];
            t.item.secretRequested.connect(a => asked.push(a.id));
            again.clicked();
            compare(asked, ["a1"]);
        }
    }

    function test_showAndHide() {
        const t = make(pageComp);
        const club = account({id: "b2", kind: "address", name: "Club", calendars: [{id: "only", name: "Club", shown: true}]});
        t.backend.finished("agenda.accounts", true, answer([account(), club]));
        compare(all(t.item, "agendaAccount").map(g => g.caption), ["Work", "Club"]);
        const rows = all(t.item, "agendaCalendar");
        compare(rows.map(r => [r.title, r.checkedState]), [["Meetings", true], ["Birthdays", false], ["Club", true]]);
        const box = boxOf(rows[1]);
        box.forceActiveFocus(Qt.TabFocusReason);
        keyClick(Qt.Key_Space);
        compare(verbs(t).slice(1), ["show a1 c2 on"]);
        compare(rows[1].checkedState, true, "at once");
        const both = account({calendars: [{id: "c1", name: "Meetings", shown: true}, {id: "c2", name: "Birthdays", shown: true}]});
        t.backend.finished("agenda.show.act", true, answer([both, club], {ok: true, changed: true}));
        compare(verbs(t).slice(2), ["refresh --asked a1"], "it was not kept: it is read");
        verify(box.activeFocus, "the keyboard stays on the check");
        keyClick(Qt.Key_Space);
        compare(verbs(t).slice(3), ["show a1 c2 off"]);
        t.backend.finished("agenda.show.act", true, answer([account(), club], {ok: true, changed: true}));
        compare(verbs(t).length, 4, "nothing to read");
        // Not done: the check goes back, and the pane says so.
        mouseClick(boxOf(rows[0]));
        compare(verbs(t).slice(4), ["show a1 c1 off"]);
        compare(rows[0].checkedState, false);
        t.backend.finished("agenda.show.act", false, answer([account(), club], {ok: false}));
        compare([rows[0].checkedState, boxOf(rows[0]).checked], [true, true]);
        compare(named(t.item, "agendaProblem").text, "It did not work. Try again in a moment.");
    }

    function test_refresh() {
        const t = make(pageComp);
        t.backend.finished("agenda.accounts", true, answer([account()]));
        named(t.item, "agendaRefresh").clicked();
        compare(verbs(t).slice(1), ["refresh --asked"]);
        t.backend.pendingActions = {"agenda.refresh.act": "refresh"};
        compare([named(t.item, "agendaRefresh").text, named(t.item, "agendaRefresh").enabled], ["Refreshing…", false]);
        // A calendar shown meanwhile is read after.
        t.item.show("a1", "c2", true);
        t.backend.finished("agenda.show.act", true, answer([account()], {ok: true}));
        compare(verbs(t).slice(2), ["show a1 c2 on"]);
        t.backend.pendingActions = {};
        t.backend.finished("agenda.refresh.act", true, answer([account()], {changed: true}));
        compare(verbs(t).slice(3), ["refresh --asked"]);
        t.backend.finished("agenda.refresh.act", true, answer([account({state: "unreachable"})], {changed: false}));
        compare(verbs(t).length, 4, "once");
        compare(named(t.item, "agendaProblem"), null, "the account says it itself");
    }

    function test_remove() {
        const t = make(pageComp);
        t.backend.finished("agenda.accounts", true, answer([account()]));
        const asked = [];
        t.item.removeRequested.connect(a => asked.push(a.id));
        const button = named(t.item, "agendaRemove");
        compare(button.Accessible.name, "Remove…, Work");
        button.clicked();
        compare(asked, ["a1"]);
        compare(t.backend.calls.length, 1, "asks first");
        const s = make(removeComp);
        s.item.openFor(account());
        compare(s.item.title, "Remove “Work”?");
        verify(s.item.destructive);
        compare(s.backend.calls, []);
        s.item.confirm();
        compare(verbs(s), ["remove a1"]);
        t.backend.finished("agenda.remove.act", true, answer([account({id: "b2"})], {ok: true, changed: true, left: true}));
        verify(named(t.item, "agendaProblem").text.indexOf("The Vault still holds") === 0);
    }

    function test_add() {
        const t = make(addComp);
        t.item.openFor(null);
        const form = t.item.form;
        verify(!t.item.confirmEnabled);
        const kinds = named(t.item, "agendaProvider").model;
        for (const k of kinds) {
            named(t.item, "agendaProvider").picked(k.id);
            verify(named(t.item, "agendaHelp").text.length > 20, k.id + " says what to do");
        }
        compare(kinds.length, Object.keys(Agenda.PROVIDERS).length);
        named(t.item, "agendaProvider").picked("google");
        verify(form.secretField.visible && !form.userField.visible && !form.passwordField.visible && !form.addressField.visible);
        compare(form.secretField.echoMode, TextInput.Password);
        form.secretField.text = "https://calendar.google.com/calendar/ical/ada%40example.org/private-0/basic.ics";
        verify(t.item.confirmEnabled);
        t.item.confirm();
        compare([t.backend.calls[0].verb, t.backend.calls[0].args, t.backend.calls[0].request.kind], ["add", [], "address"]);
        compare(form.secretField.text, "", "emptied when it goes");
        t.backend.finished("agenda.add.act", false, '{"ok":false,"why":"refused"}');
        verify(t.item.shown);
        verify(t.item.errorText.indexOf("The server refuses this address") === 0, t.item.errorText);

        named(t.item, "agendaProvider").picked("nextcloud");
        compare(t.item.errorText, "");
        verify(!form.secretField.visible && form.userField.visible && form.passwordField.visible && form.addressField.visible);
        form.addressField.text = "cloud.example.org";
        form.userField.text = "ada";
        form.passwordField.text = "hush";
        t.item.confirm();
        compare(t.backend.calls[1].request, {kind: "caldav", address: "cloud.example.org", user: "ada", password: "hush", name: ""});
        compare([form.passwordField.text, form.userField.text], ["", "ada"], "what is not secret stays, to be corrected");
        t.backend.finished("agenda.add.act", false, '{"ok":false,"why":"refused"}');
        verify(t.item.errorText.indexOf("app password") > 0, t.item.errorText);
        form.passwordField.text = "hush";
        t.item.confirm();
        t.backend.finished("agenda.add.act", true, '{"ok":true,"account":{}}');
        verify(!t.item.shown);

        named(t.item, "agendaProvider")?.picked("icloud");
        t.item.openFor(null);
        compare([t.item.provider, form.userField.text, form.addressField.text], ["google", "", ""], "nothing of the last time");
        form.secretField.text = "https://x";
        t.item.cancel();
        compare(form.secretField.text, "");
    }

    function test_secretAgain() {
        const t = make(addComp);
        t.item.openFor(account());
        compare([t.item.title, t.item.message], ["Password of “Work”", "ada on cloud.example.org"]);
        compare(named(t.item, "agendaProvider"), null);
        const form = t.item.form;
        verify(form.passwordField.visible && !form.userField.visible && !form.nameField.visible && !form.addressField.visible);
        form.passwordField.text = "new";
        t.item.confirm();
        compare(t.backend.calls[0].request, {id: "a1", password: "new"});
        t.item.close();
        t.item.openFor(account({kind: "address", name: "Club"}));
        compare(t.item.title, "Address of “Club”");
        verify(form.secretField.visible && !form.passwordField.visible);
    }

    function test_everyReasonHasItsWords() {
        const t = make(addComp);
        t.item.openFor(null);
        named(t.item, "agendaProvider").picked("server");
        const seen = [];
        for (const why of ["address", "refused", "unreachable", "unreadable", "certificate", "nothing", "full", "vault", "plain", "known", "disk"]) {
            t.item.form.addressField.text = "a";
            t.item.form.userField.text = "a";
            t.item.form.passwordField.text = "a";
            t.item.confirm();
            t.backend.finished("agenda.add.act", false, JSON.stringify({ok: false, why: why}));
            verify(t.item.errorText !== "" && seen.indexOf(t.item.errorText) < 0, why);
            seen.push(t.item.errorText);
        }
    }

    function test_devSessionChangesNothing() {
        const t = make(pageComp, {devSession: true});
        t.backend.finished("agenda.accounts", true, answer([account()]));
        t.item.refresh("");
        const row = all(t.item, "agendaCalendar")[0];
        mouseClick(boxOf(row));
        compare(verbs(t), ["accounts", "accounts"], "read again: the check goes back");
        t.backend.finished("agenda.accounts", true, answer([account()]));
        compare(boxOf(row).checked, true);
        const s = make(addComp, {devSession: true});
        s.item.openFor(null);
        s.item.form.secretField.text = "https://x";
        s.item.confirm();
        compare(s.backend.calls, []);
        verify(s.item.shown);
        compare(s.item.errorText, "Not applied in a dev session.");
    }
}
