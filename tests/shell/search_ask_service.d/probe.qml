pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Grassfield.Ui
import qs.search
import qs.services

// A question to a service on the REAL Search and the real grassfield-ask, whose agent and unit are stand-ins (tests/shell/search_ask_service.sh runs it
// and reads what the agent got). Prints "search-ask-service: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var until: null
    property string waited: ""
    property int ticks: 0

    // The results without the ways on that Search offers when nothing is found (Search.elsewhere), and whether it says that nothing was.
    readonly property var rows: search.items.filter(i => i.kind !== "elsewhere")
    readonly property bool none: search.nothingFound || search.groups.some(g => g.id === "elsewhere")

    function check(name: string, ok: bool): void {
        if (!ok)
            failures.push(name);
    }

    // Runs `then` once `cond` holds; 10 s without it is a failure.
    function when(name: string, cond: var, then: var): void {
        waited = name;
        until = {cond: cond, then: then};
        ticks = 0;
    }

    function finish(): void {
        console.log(failures.length === 0 ? "search-ask-service: PASS" : "search-ask-service: FAIL " + failures.join("; "));
        Qt.exit(failures.length === 0 ? 0 : 1);
    }

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            const u = root.until;
            if (u === null)
                return;
            if (u.cond()) {
                root.until = null;
                u.then();
            } else if (++root.ticks > 500) {
                root.check("waited in vain for " + root.waited + " (" + JSON.stringify(search.detail) + " " + search.ipc.askServices() + ")", false);
                root.finish();
                root.until = null;
            }
        }
    }

    Component {
        id: later

        AskService {}
    }

    Search {
        id: search
        showApps: false
        showDocuments: false
        showRecents: false
    }

    function told(): var {
        return JSON.parse(search.ipc.askServices())[0];
    }

    function ask(text: string): void {
        if (!search.open)
            search.show("");
        search.setQuery(text);
        search.activate(search.items.find(i => i.kind === "ask"), false);
    }

    function ended(): bool {
        return search.detail !== null && search.detail.state !== "waiting";
    }

    function ids(): string {
        return search.detail.actions.map(a => a.id).join(" ");
    }

    // The configuration has Codex on and Claude off (search_ask_service.sh); the rest sets the switches itself.
    Component.onCompleted: when("the switches of Settings", () => search.codex.enabled, () => {
        check("each service has its own switch", !search.claude.enabled);
        search.codex.enabled = false;
        start();
    })

    function start(): void {
        search.show("");
        search.setQuery("zqx sky");
        check("off: no row", root.rows.length === 0);
        when("Settings to hear that the agent is there", () => told().state === "found", () => {
            check("off, it says so and no account", !told().on && told().account === "");
            search.claude.enabled = true;
            check("on: it is asked", told().on && told().state === "looking");
            when("the agent's account", () => told().state === "ready", offered);
        });
    }

    function offered(): void {
        check("its account: " + told().account, told().account === "a@b.example · max");
        search.setQuery("zqx sky");
        const row = root.rows[0];
        check("one row, that says where it goes: " + JSON.stringify(row), root.rows.length === 1 && row.key === "ask:claude" && row.title === "zqx sky" && row.subtitle === "Sent to Anthropic, with Claude");
        check("it is not chosen for the person", search.selected === -1 && root.none);
        search.activateSelected(false);
        check("Return right after typing sends nothing", search.detail === null);
        search.setQuery("summarize some words");
        check("no text command and no Say without a model of this computer: " + search.items.map(i => i.key), search.items.every(i => i.kind !== "text" && i.kind !== "say"));
        ask("why is it blue?");
        check("it waits, with Stop, and says where it went", search.detail.state === "waiting" && ids() === "stop" && search.detail.subtitle === "Sent to Anthropic, with Claude");
        when("an answer", ended, answered);
    }

    function answered(): void {
        check("the whole answer, its marks off: " + search.detail.text, search.detail.text === "The sky is blue." && search.detail.message === "A model can be wrong." && ids() === "copy");
        const lines = "first line\nthe rest of it";
        whole(lines);
        const long = "a long question " + "with many words ".repeat(12) + "and its end";
        whole(long);
        // Sent once it was read: the second of two quick Returns was meant for the row.
        ask(lines);
        search.chooseDetailAction("send");
        check("a second Return at once sends nothing", search.question === null && search.detail.state === "done" && ids() === "send");
        const from = Date.now();
        when("the time to read", () => Date.now() - from > Tokens.panelAlertArmMs + 50, read);
    }

    function read(): void {
        search.chooseDetailAction("send");
        check("Send sends it: " + JSON.stringify(search.detail), search.detail.state === "waiting" && search.detail.title === "first line the rest of it" && ids() === "stop");
        when("the answer to the text shown whole", ended, () => slow());
    }

    // A text its row cannot show whole: chosen, it is shown whole and nothing leaves.
    function whole(text: string): void {
        ask(text);
        check("shown whole first: " + JSON.stringify(search.detail), search.question === null && search.detail.state === "done" && search.detail.text === text.trim() && ids() === "send" && search.detail.actions[0].text === "Send to Anthropic" && search.detail.subtitle === "Not sent yet" && search.detail.message.startsWith("Anthropic gets this text when"));
        search.setQuery("zqx away");
        search.runDetailAction("send");
        check("and typing something else gives it up", search.question === null && search.detail === null && search.askedText === "");
    }

    function slow(): void {
        ask("slow one");
        when("its first words", () => search.detail.text !== "", () => {
            check("shown while it goes on", search.detail.state === "waiting" && search.detail.text === "The");
            search.runDetailAction("stop");
            check("Stop keeps what came", search.detail.state === "done" && search.detail.text === "The" && ids() === "copy again");
            search.runDetailAction("again");
            check("Try Again sends the same to the same", search.detail.state === "waiting" && search.detail.title === "slow one" && search.detail.subtitle.startsWith("Sent to Anthropic"));
            when("the second try", () => search.detail.text !== "", () => {
                search.closeForLock();
                check("a lock ends it and forgets it", search.question === null && search.detail === null && search.askedText === "");
                ask("limit me");
                when("the end at a limit", ended, refused);
            });
        });
    }

    function refused(): void {
        check("the reason in our words: " + search.detail.message, search.detail.state === "failed" && search.detail.message.indexOf("limit") >= 0 && search.detail.message.indexOf("canary") < 0 && ids() === "again");
        ask("give it a tool");
        when("the end of a loose agent", ended, () => {
            check("it is stopped: " + search.detail.message, search.detail.state === "failed" && search.detail.text === "" && search.detail.message.indexOf("limited to a question") >= 0);
            search.setQuery("zqx again");
            check("and its row is gone", root.rows.length === 0 && !search.claude.ready);
            check("Settings hears it", told().state === "old");
            search.claude.state = "ready";
            check("even when it says again that it can be asked", !search.claude.ready && told().state === "old");
            // Search goes some seconds after its last use: the next one knows it too.
            const next = later.createObject(root, {service: search.claude.service, enabled: true});
            next.state = "ready";
            let end = "";
            next.ask("zqx", {piece: () => {}, end: why => end = why});
            check("nor by a Search built after this one: " + end, !next.ready && next.summary().state === "old" && end === "old");
            next.destroy();
            search.localModel.found = {state: "present", models: ["m:1b"], readers: [], sizes: {"m:1b": 1}};
            search.setQuery("zqx here");
            check("a model of this computer still answers, and no other: " + search.items.map(i => i.key), root.rows.length === 1 && root.rows[0].key === "ask");
            search.localModel.found = {state: "absent", models: [], readers: [], sizes: {}};
            AskStopped.ids = [];
            search.setQuery("zqx again");
            check("(there again for the rest)", root.rows.length === 1);
            const row = root.rows[0];
            search.claude.enabled = false;
            search.setQuery("zqx off");
            check("turned off: no row", root.rows.length === 0);
            search.activate(row, false);
            check("and a row drawn before sends nothing", search.detail === null && search.question === null);
            other();
        });
    }

    // The second service: its own switch, its own row, its own agent.
    function other(): void {
        const codex = () => JSON.parse(search.ipc.askServices())[1];
        when("Settings to hear of the other agent", () => codex().state === "found", () => {
            search.codex.enabled = true;
            when("the other account", () => codex().state === "ready", () => {
                check("how it is signed in", codex().account === "ChatGPT");
                search.setQuery("zqx both");
                const row = root.rows[0];
                check("its own row: " + JSON.stringify(row), root.rows.length === 1 && row.key === "ask:codex" && row.subtitle === "Sent to OpenAI, with Codex");
                ask("and now?");
                when("its answer", ended, () => {
                    check("its answer: " + search.detail.text, search.detail.text === "It is grey." && search.detail.subtitle === "Sent to OpenAI, with Codex");
                    search.claude.enabled = true;
                    when("both", () => told().state === "ready" || told().state === "old", () => {
                        search.setQuery("zqx both");
                        check("one row each, in order: " + root.rows.map(i => i.key), root.rows.map(i => i.key).join(" ") === "ask:claude ask:codex");
                        finish();
                    });
                });
            });
        });
    }
}
