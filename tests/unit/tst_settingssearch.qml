import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/settings/qml" as SettingsQml

// Settings > Search (docs/audits/settings-parity-2026-10-26.md § Search): one switch
// per kind of result, each writing its search.show* key, and Delete Search History…, which only asks (Main confirms, then
// writes search.historyResetAt). The clipboard history's group (ADR-0034 step 3): Results from Clipboard, the time the history
// is available, Keep clipboard history after logging out (both inactive while the history is off), and Clear Clipboard
// History…, which only asks; clearClipboard writes the clear keys in one write. The store is a fake.
TestCase {
    id: testCase
    name: "SettingsSearch"
    width: 508
    height: 700
    visible: true
    when: windowShown

    Component {
        id: storeComponent
        QtObject {
            property var values: Object.assign({}, SettingsContract.ALL_DEFAULTS)
            property var writes: []
            function value(key: string): var {
                return values[key];
            }
            function setMany(entries: var): bool {
                writes.push(entries);
                values = Object.assign({}, values, entries);
                return true;
            }
            function set(key: string, v: var): bool {
                const e = {};
                e[key] = v;
                return setMany(e);
            }
        }
    }

    Component {
        id: pageComponent
        SettingsQml.SearchPage {
            width: 508
            height: 700
        }
    }

    // The shell's answers to askShellForModels, one after the other; the last one again after that.
    Component {
        id: backendComponent
        QtObject {
            id: fake
            property var answers: []
            property int asked: 0
            signal finished(string tag, bool ok, string output)
            property bool installed: false
            property bool voice: false
            function hasCommand(name: string): bool {
                return name === "ollama" && installed || name === "spd-say" && voice;
            }
            function askShellForModels(tag: string): void {
                const a = answers[Math.min(asked, answers.length - 1)];
                asked++;
                Qt.callLater(() => fake.finished(tag, a !== null, a === null ? "" : JSON.stringify(a) + "\n"));
            }
            // The same for askShellForServices; none: no shell.
            property var services: [null]
            property int serviceAsked: 0
            function askShellForServices(tag: string): void {
                const a = services[Math.min(serviceAsked, services.length - 1)];
                serviceAsked++;
                Qt.callLater(() => fake.finished(tag, a !== null, a === null ? "" : JSON.stringify(a) + "\n"));
            }
        }
    }

    function make(answers, values, services) {
        const store = createTemporaryObject(storeComponent, testCase);
        store.values = Object.assign({}, store.values, values ?? {});
        const backend = answers ? createTemporaryObject(backendComponent, testCase, {answers: answers, services: services ?? [null]}) : null;
        const page = createTemporaryObject(pageComponent, testCase, {store: store, backend: backend});
        verify(page);
        return {store: store, page: page, backend: backend};
    }

    function row(t, title) {
        return find(t.page.contentItem, i => i.title === title && i.subtitle !== undefined);
    }

    readonly property var twoModels: ({state: "present", models: [{name: "llama3.2:3b", size: 2019393189}, {name: "mistral:7b", size: 4113301824}]})

    // Ask (ADR-0094 slice 1.3): the models the shell found, which one is asked and what it takes.
    function test_askModels() {
        const t = make([{state: "looking", models: []}, twoModels]);
        verify(!row(t, "Model").visible, "nothing is said before the answer");
        verify(!row(t, "No model found").visible);
        tryVerify(() => row(t, "Model").visible, 3000);
        compare(t.backend.asked, 2, "asked again while the shell looks");
        const box = named(t.page.contentItem, "Model");
        compare(box.model.map(m => m.id), ["llama3.2:3b", "mistral:7b"]);
        compare(box.value, "llama3.2:3b", "the first one without a choice");
        verify(row(t, "Model").subtitle.indexOf("2.0 GB") > 0, row(t, "Model").subtitle);
        box.picked("mistral:7b");
        compare(last(t.store), {"search.localModel.model": "mistral:7b"});
        compare(box.value, "mistral:7b");
        verify(row(t, "Model").subtitle.indexOf("4.1 GB") > 0, row(t, "Model").subtitle);
        t.store.set("search.localModel.model", "gone:1b");
        compare(box.value, "llama3.2:3b", "a model that was removed: the first one, as the shell does");
    }

    // Say (slice 2.5): offered with a model that passed, and the page says so when the chosen one did not.
    function test_say() {
        const some = Object.assign({}, twoModels, {sayWith: "mistral:7b", models: twoModels.models.map(m => Object.assign({say: m.name === "mistral:7b"}, m))});
        const t = make([some]);
        tryVerify(() => row(t, "Say what you want done").visible);
        compare(named(t.page.contentItem, "Model").value, "mistral:7b", "without a choice, the one that passed, as the shell does");
        verify(row(t, "Say what you want done").subtitle.indexOf("nothing runs before") > 0);
        t.store.set("search.localModel.model", "llama3.2:3b");
        verify(row(t, "Say what you want done").subtitle.indexOf("Not with this model") === 0, row(t, "Say what you want done").subtitle);
        verify(row(t, "Say what you want done").subtitle.indexOf("mistral:7b") > 0, "it names one that did");
        t.store.set("search.localModel.model", "mistral:7b");
        verify(row(t, "Say what you want done").subtitle.indexOf("nothing runs before") > 0);
        t.store.set("search.localModel.enabled", false);
        verify(!row(t, "Say what you want done").visible);
        t.store.set("search.askServices.claude", true);
        verify(row(t, "Say what you want done").visible, "a service that is on does it too (Q-187)");
        verify(row(t, "Say what you want done").subtitle.indexOf("nothing runs before") > 0);
        const old = make([twoModels]);
        tryVerify(() => row(old, "Model").visible);
        verify(!row(old, "Say what you want done").visible, "a shell that does not say it");
    }

    // The answers read aloud (ADR-0123 D-10): off as shipped, offered once there is a voice; without one, the line that installs it.
    function test_readAloud() {
        const t = make([twoModels]);
        const aloud = () => row(t, "Read Answers Aloud");
        verify(aloud().visible);
        verify(aloud().subtitle.endsWith("grassland install speech-dispatcher espeak-ng"), aloud().subtitle);
        const toggle = named(t.page.contentItem, "Read Answers Aloud");
        verify(!toggle.visible && !toggle.checked, "no switch that would do nothing");
        t.page.watchMs = 10;
        const copy = find(aloud(), i => i.push === true && i.text !== undefined);
        verify(copy.visible);
        copy.clicked();
        compare(t.page.voiceCopied, true);
        t.backend.voice = true;
        t.page.findVoice();
        tryVerify(() => toggle.visible);
        verify(!copy.visible);
        verify(aloud().subtitle.indexOf("Escape stops him") > 0);
        toggle.toggled(true);
        compare(last(t.store), {"jose.readAloud": true});
        t.store.set("accessibility.screenReader", true);
        verify(aloud().subtitle.indexOf("screen reader is on") > 0);
        t.store.set("search.localModel.enabled", false);
        verify(!aloud().visible, "nobody answers");
        t.store.set("search.askServices.claude", true);
        verify(aloud().visible, "a service does");
    }

    // What José may look through (ADR-0123 D-11): nothing as shipped, one switch each, and no row without a model of this computer.
    function test_looksIn_data() {
        return [{tag: "memos", title: "Look Through My Memos"}, {tag: "messages", title: "Look Through My Messages"}, {tag: "notifications", title: "Look Through My Notifications"}];
    }

    function test_looksIn(data) {
        const t = make([twoModels]);
        verify(row(t, data.title).visible);
        const toggle = named(t.page.contentItem, data.title);
        verify(!toggle.checked, "off as shipped");
        toggle.toggled(true);
        const e = {};
        e["jose.looksIn." + data.tag] = true;
        compare(last(t.store), e);
        t.store.set("search.localModel.enabled", false);
        t.store.set("search.askServices.claude", true);
        verify(!row(t, data.title).visible, "a service never gets them");
    }

    function test_askSwitch() {
        const t = make([twoModels]);
        tryVerify(() => row(t, "Model").visible);
        const toggle = named(t.page.contentItem, "Ask José from Search");
        verify(toggle.checked, "on by default: it does nothing without a model");
        toggle.toggled(false);
        compare(last(t.store), {"search.localModel.enabled": false});
        verify(!row(t, "Model").visible);
        const asked = t.backend.asked;
        toggle.toggled(true);
        compare(t.backend.asked, asked + 1, "turned on: asked again");
        // The shell may not have read the switch yet.
        const off = make([{state: "off", models: []}, twoModels]);
        tryVerify(() => row(off, "Model").visible, 3000);
        const never = make([twoModels], {"search.localModel.enabled": false});
        compare(never.backend.asked, 0, "off: nothing is asked");
    }

    function claude(on, state, account) {
        return [{id: "claude", on: on, state: state, account: account ?? ""}];
    }
    function codex(on, state, account) {
        return [{id: "codex", on: on, state: state, account: account ?? ""}];
    }

    // The service (ADR-0094 D-2, slice 8.1): off until it is turned on here, with what is sent and by whom in words.
    function test_service() {
        const t = make([twoModels], {}, [claude(false, "looking"), claude(false, "found"), claude(true, "looking"), claude(true, "ready", "a@b.example · max")]);
        const toggle = named(t.page.contentItem, "Ask Claude from Search");
        verify(!row(t, "Claude").visible, "nothing before the agent is found");
        tryVerify(() => row(t, "Claude").visible, 3000);
        verify(!toggle.checked, "off by default");
        verify(!row(t, "Claude account").visible);
        const says = row(t, "Claude").subtitle;
        for (const word of ["Anthropic", "Claude Code", "account", "date", "version", "shell", "folder", "identifies this computer"])
            verify(says.indexOf(word) >= 0, word + ": " + says);
        const asked = t.backend.serviceAsked;
        toggle.toggled(true);
        compare(last(t.store), {"search.askServices.claude": true});
        compare(t.backend.serviceAsked, asked + 1, "turned on: asked again");
        tryVerify(() => row(t, "Claude account").visible, 3000);
        compare(row(t, "Claude account").subtitle, "Signed in as a@b.example · max");
        toggle.toggled(false);
        compare(last(t.store), {"search.askServices.claude": false});
        verify(!row(t, "Claude account").visible);
    }

    // Two services: each has its switch and its account, and the one whose agent is not there has no row.
    function test_services() {
        const t = make([twoModels], {}, [claude(false, "found").concat(codex(false, "absent")), claude(false, "found").concat(codex(false, "found")), claude(false, "found").concat(codex(true, "ready", "ChatGPT"))]);
        tryVerify(() => row(t, "Claude").visible, 3000);
        verify(!row(t, "Codex").visible);
        t.page.findServices();
        tryVerify(() => row(t, "Codex").visible, 3000);
        const says = row(t, "Codex").subtitle;
        for (const word of ["OpenAI", "Codex", "account", "version", "identifies this computer"])
            verify(says.indexOf(word) >= 0, word + ": " + says);
        named(t.page.contentItem, "Ask Codex from Search").toggled(true);
        compare(last(t.store), {"search.askServices.codex": true});
        tryVerify(() => row(t, "Codex account").visible, 3000);
        compare(row(t, "Codex account").subtitle, "Signed in with ChatGPT");
        verify(!row(t, "Claude account").visible);
        verify(!named(t.page.contentItem, "Ask Claude from Search").checked, "one switch, one service");
        const key = make([twoModels], {"search.askServices.codex": true}, [codex(true, "ready", "API")]);
        tryVerify(() => row(key, "Codex account").visible, 3000);
        compare(row(key, "Codex account").subtitle, "Signed in with an API key");
    }

    // The shell has not read the switch yet: it is asked again.
    function test_serviceJustOn() {
        const t = make([twoModels], {"search.askServices.claude": true}, [claude(false, "found"), claude(true, "ready", "a@b.example")]);
        tryVerify(() => row(t, "Claude account").visible, 3000);
        compare(row(t, "Claude account").subtitle, "Signed in as a@b.example");
        compare(find(row(t, "Claude account"), i => i.accessibleName === "Ask Claude from Search").visible, false, "one switch for a service");
    }

    function test_serviceState_data() {
        return [
            {tag: "signed-out", state: "signed-out", line: "signed out"},
            {tag: "old", state: "old", line: "limited to a question"},
            {tag: "elsewhere", state: "elsewhere", line: "elsewhere than to Anthropic"},
            {tag: "error", state: "error", line: "doesn’t say"},
            {tag: "absent", state: "absent", line: "isn’t installed"},
            {tag: "shim", state: "shim", line: "installed with mise or asdf"},
            {tag: "ready", state: "ready", line: "Signed in"},
            {tag: "unknown", state: "new", line: ""}
        ];
    }

    function test_serviceState(data) {
        const t = make([twoModels], {"search.askServices.claude": true}, [claude(true, data.state)]);
        tryCompare(t.backend, "serviceAsked", 1);
        wait(0);
        wait(0);
        verify(row(t, "Claude").visible, "its switch is on: it can be turned off");
        compare(row(t, "Claude account").visible, data.line !== "");
        if (data.line !== "")
            verify(row(t, "Claude account").subtitle.indexOf(data.line) >= 0, row(t, "Claude account").subtitle);
    }

    // Installed with a version manager: the row says why Search can't use it, instead of nothing, and has no switch.
    function test_onlyThroughAVersionManager() {
        const t = make([twoModels], {}, [claude(false, "shim").concat(codex(false, "found"))]);
        tryCompare(t.backend, "serviceAsked", 1);
        tryVerify(() => row(t, "Claude").visible, 3000);
        verify(row(t, "Claude").subtitle.indexOf("Claude Code was installed with mise or asdf") === 0, row(t, "Claude").subtitle);
        const toggle = title => find(row(t, title), i => i.accessibleName === "Ask " + title + " from Search");
        compare(toggle("Claude").visible, false);
        compare(row(t, "Claude account").visible, false, "said once");
        compare(toggle("Codex").visible, true);
        verify(row(t, "Codex").subtitle.indexOf("Sends your question, and what goes with it, to OpenAI") === 0);
    }

    // The page says all that a service gets, and what José's panel sends without Search (docs/specs/ask-services.md section 2).
    function test_whatGoesToAService() {
        const t = make([twoModels], {}, [claude(false, "found")]);
        tryVerify(() => row(t, "Claude").visible, 3000);
        const said = find(t.page, i => String(i.captionDetail ?? "").indexOf("goes to a service before you choose it") > 0)?.captionDetail ?? "";
        for (const part of ["Return", "earlier ones", "their answers", "the passages of a file", "shown them to you whole", "the list of what José can do"])
            verify(said.indexOf(part) > 0, part + " is in: " + said);
    }

    function test_noService_data() {
        return [
            {tag: "not installed", answer: claude(false, "absent")},
            {tag: "no shell", answer: null},
            {tag: "not an answer", answer: "refused"},
            {tag: "another service", answer: [{id: "other", on: false, state: "found"}, null]}
        ];
    }

    function test_noService(data) {
        const t = make([twoModels], {}, [data.answer]);
        tryCompare(t.backend, "serviceAsked", 1);
        wait(0);
        wait(0);
        verify(!row(t, "Claude").visible);
        verify(!row(t, "Claude account").visible);
    }

    // The page's own sentence stays true whatever is on.
    function test_promise() {
        const t = make([twoModels]);
        verify(t.page.headingDetail.indexOf("never leaves") < 0);
        verify(/unless you choose to search the web or to ask a model that is not on it\.$/.test(t.page.headingDetail), t.page.headingDetail);
    }

    function test_noModel_data() {
        return [
            {tag: "not installed", answer: {state: "absent", models: []}, line: "isn’t installed", remedy: "grassland install ollama"},
            {tag: "not running", answer: {state: "absent", models: []}, installed: true, line: "isn’t running", remedy: "systemctl enable --now ollama"},
            {tag: "another account's", answer: {state: "absent", models: [], other: true}, installed: true, line: "a container", remedy: ""},
            {tag: "no model", answer: {state: "present", models: [], sayWith: "good:4b"}, installed: true, line: "no model", remedy: "ollama pull good:4b"},
            {tag: "not a model", answer: {state: "present", models: [null, {name: 3, size: 1}, {name: "", size: 9}, {name: "a:1b"}], sayWith: "good:4b"}, installed: true, line: "no model", remedy: "ollama pull good:4b"},
            {tag: "no shell", answer: null, line: ""},
            {tag: "not an answer", answer: "refused", line: ""}
        ];
    }

    function test_noModel(data) {
        const t = make([data.answer]);
        t.backend.installed = data.installed === true;
        tryCompare(t.backend, "asked", 1);
        wait(0);
        wait(0);
        verify(!row(t, "Model").visible);
        const none = row(t, "No model found");
        compare(none.visible, data.line !== "");
        if (data.line === "")
            return;
        verify(none.subtitle.indexOf(data.line) > 0, none.subtitle);
        // The line to type is on the page and goes to the clipboard as it is.
        const copy = find(none, i => i.push === true && i.text !== undefined);
        compare(copy.visible, data.remedy !== "");
        verify(none.subtitle.indexOf("%1") < 0 && none.subtitle.endsWith(data.remedy), none.subtitle);
        if (data.remedy === "")
            return;
        copy.clicked();
        compare(copy.text, "Copied");
        pasted.clear();
        pasted.paste();
        compare(pasted.text, data.remedy);
    }

    TextEdit {
        id: pasted
        visible: false
    }

    // Ollama started, or a model that came, while the page is there: the page sees it without being asked.
    function test_modelComes() {
        const t = make([{state: "absent", models: []}, {state: "looking", models: []}, twoModels]);
        tryVerify(() => row(t, "No model found").visible);
        t.page.watchMs = 50;
        tryVerify(() => t.backend.asked === 2);
        wait(0);
        verify(row(t, "No model found").visible, "what was found stays while the shell looks again");
        tryVerify(() => row(t, "Model").visible, 3000);
        verify(!row(t, "No model found").visible);
        const asked = t.backend.asked;
        wait(200);
        compare(t.backend.asked, asked, "found: asked no more");
    }

    // The person's own program that passes the questions on is named.
    function test_passedOn() {
        const t = make([Object.assign({by: "ssh"}, twoModels)]);
        tryVerify(() => row(t, "Model").visible);
        verify(row(t, "Model").subtitle.indexOf("ssh") > 0 && row(t, "Model").subtitle.indexOf("2.0 GB") > 0, row(t, "Model").subtitle);
    }

    function find(item, pred) {
        if (!item)
            return null;
        if (pred(item))
            return item;
        const kids = item.children || [];
        for (let i = 0; i < kids.length; i++) {
            const hit = find(kids[i], pred);
            if (hit)
                return hit;
        }
        if (item.contentItem && item.contentItem !== item) {
            const hit = find(item.contentItem, pred);
            if (hit)
                return hit;
        }
        return null;
    }

    function named(root, name) {
        return find(root, i => i.accessibleName === name);
    }

    function last(store) {
        return store.writes[store.writes.length - 1];
    }

    function test_resultSwitches_data() {
        return [
            {tag: "apps", name: "Apps", key: "search.showApps"},
            {tag: "calculator", name: "Calculator", key: "search.showCalculator"},
            {tag: "conversions", name: "Conversions", key: "search.showConversions"},
            {tag: "documents", name: "Documents", key: "search.showDocuments"},
            {tag: "recents", name: "Recent Documents", key: "search.showRecents"},
            {tag: "settings", name: "Settings", key: "search.showSettings"},
            {tag: "commands", name: "System Commands", key: "search.showCommands"}
        ];
    }

    function test_resultSwitches(data) {
        const t = make();
        const toggle = named(t.page.contentItem, "Show " + data.name + " in Search");
        verify(toggle, data.name);
        verify(toggle.checked, "on by default");
        toggle.toggled(false);
        const e = {};
        e[data.key] = false;
        compare(last(t.store), e);
        verify(!toggle.checked);
    }

    // The kinds of result are rows of the one anatomy (UI audit of 2026-12-09, 5.10): one line, settings.rowHeight from one
    // separator to the next, each with its monochrome symbol; the group's caption says what the switches are for.
    function test_rowPitch() {
        const t = make();
        const a = named(t.page.contentItem, "Show Apps in Search");
        const b = named(t.page.contentItem, "Show Calculator in Search");
        const ya = a.mapToItem(t.page.contentItem, 0, 0).y;
        const yb = b.mapToItem(t.page.contentItem, 0, 0).y;
        compare(yb - ya, Tokens.settingsRowHeight + 1);
        const group = find(t.page.contentItem, i => i.caption === "Search Results" && i.captionDetail !== undefined);
        verify(group);
        compare(group.captionDetail, "Allows these results to appear in Search.");
        const row = find(t.page.contentItem, i => i.title === "Calculator" && i.symbol !== undefined);
        compare(row.symbol, "calculator");
    }

    function test_deleteHistory() {
        const t = make();
        let asked = 0;
        t.page.historyDeleteRequested.connect(() => asked++);
        const button = find(t.page.contentItem, i => i.text === "Delete Search History…" && i.clicked !== undefined);
        verify(button);
        const writes = t.store.writes.length;
        button.clicked();
        compare(asked, 1);
        // Only asks: nothing is forgotten before Main's confirmation.
        compare(t.store.writes.length, writes);
    }
    function test_clipboardSwitch() {
        const t = make();
        const toggle = named(t.page.contentItem, "Results from Clipboard");
        verify(toggle);
        verify(!toggle.checked, "off by default (CB-3)");
        const retention = named(t.page.contentItem, "Clipboard history is available in Search for");
        const keep = named(t.page.contentItem, "Keep clipboard history after logging out");
        verify(retention && keep);
        verify(!retention.enabled && !keep.enabled, "inactive while the history is off");
        toggle.toggled(true);
        compare(last(t.store), {"search.clipboard.enabled": true});
        verify(toggle.checked && retention.enabled && keep.enabled);
    }

    function test_clipboardRetention() {
        const t = make();
        t.store.set("search.clipboard.enabled", true);
        const retention = named(t.page.contentItem, "Clipboard history is available in Search for");
        compare(retention.value, "8h", "8 hours by default");
        compare(retention.model.map(c => c.id).join(" "), "30m 8h 7d");
        retention.picked("7d");
        compare(last(t.store), {"search.clipboard.retention": "7d"});
        compare(retention.value, "7d");
    }

    function test_clipboardKeepOnDisk() {
        const t = make();
        t.store.set("search.clipboard.enabled", true);
        const keep = named(t.page.contentItem, "Keep clipboard history after logging out");
        verify(!keep.checked, "off by default");
        keep.toggled(true);
        compare(last(t.store), {"search.clipboard.keepOnDisk": true});
    }

    function test_clearClipboardHistory() {
        const t = make();
        let asked = 0;
        t.page.clipboardClearRequested.connect(() => asked++);
        const button = find(t.page.contentItem, i => i.text === "Clear Clipboard History…" && i.clicked !== undefined);
        verify(button);
        verify(button.enabled, "available while the history is off: pinned items stay");
        const writes = t.store.writes.length;
        button.clicked();
        compare(asked, 1);
        compare(t.store.writes.length, writes, "only asks");
        // Confirmed: the unpinned items, in one write; with "Also delete pinned items", the pinned ones in the same write.
        t.page.clearClipboard(false);
        compare(Object.keys(last(t.store)).join(), "search.clipboard.clearedAt");
        verify(last(t.store)["search.clipboard.clearedAt"] > 0);
        t.page.clearClipboard(true);
        compare(Object.keys(last(t.store)).sort().join(), "search.clipboard.clearedAt,search.clipboard.pinnedClearedAt");
        compare(last(t.store)["search.clipboard.clearedAt"], last(t.store)["search.clipboard.pinnedClearedAt"]);
    }
}
