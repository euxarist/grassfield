pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.search
import qs.services
import Grassfield.Ui

// Ask on the REAL Search, its LocalModel and curl, against tests/shell/search_ask.d/ollama.py (tests/shell/search_ask.sh runs it and
// reads what the servers saw). Prints "search-ask: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var steps: []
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

    // Runs `then` once `cond` holds; 8 s without it is a failure.
    function when(name: string, cond: var, then: var): void {
        waited = name;
        until = {cond: cond, then: then};
        ticks = 0;
    }

    function finish(): void {
        console.log(failures.length === 0 ? "search-ask: PASS" : "search-ask: FAIL " + failures.join("; "));
        Qt.exit(failures.length === 0 ? 0 : 1);
    }

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            // An error in a step leaves no condition behind: it is a failure too.
            const u = root.until ?? {cond: () => false};
            if (++root.ticks > 400) {
                root.until = null;
                root.check("waited in vain for " + root.waited + " (" + JSON.stringify(search.detail) + ")", false);
                root.finish();
            } else if (u.cond()) {
                root.until = null;
                // After what the same change put off: the results are made again one turn after the model is found.
                Qt.callLater(u.then);
            }
        }
    }

    Search {
        id: search
        showApps: false
        showDocuments: false
        showRecents: false
    }

    // Asks `text` through the row, as a click does.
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

    // The stand-in has another program's name: what Search says of where a question goes names it.
    function passedOn(): void {
        search.show("");
        when("the model behind a tunnel", () => search.localModel.model !== "", () => {
            search.setQuery("zqx lake");
            check("the row names what passes it on: " + root.rows[0]?.subtitle, root.rows[0]?.subtitle === "Through ssh, with test:1b");
            check("and Settings hears it", JSON.parse(search.ipc.localModels()).by === "ssh");
            check("so does the row that hands a picture over: " + search.screenText.entries.map(e => e.subtitle).join("; "),
                search.screenText.entries.length === 2 && search.screenText.entries.every(e => /Through ssh, with (test|vision):1b/.test(e.subtitle)));
            search.panelWidth = 320;
            ask("a text that fits in a panel, but not in one so narrow");
            check("the width is the panel's", search.detail.state === "done" && ids() === "send");
            search.panelWidth = Tokens.searchWidth;
            check("a long question about a picture is shown first, with the model that reads pictures", search.readFirst(root.long, () => {}, true) && search.detail.message.startsWith("Through ssh, with vision:1b."));
            search.setQuery("summarize " + root.long);
            search.activate(search.items.find(i => i.kind === "text"), false);
            check("a text command on a long text shows it whole first", search.detail.state === "done" && search.detail.text === root.long && /^send-/.test(ids()));
            ask(root.long);
            check("so does a long question: " + JSON.stringify(search.detail), search.detail.state === "done" && search.detail.text === root.long && ids() === "send"
                && search.detail.message === "Through ssh, with test:1b. Nothing is sent before you choose Send.");
            search.runDetailAction("send");
            when("its answer", ended, () => {
                check("sent when it is chosen", search.detail.state === "done" && search.detail.subtitle === "Through ssh, with test:1b");
                ask("turn into socat");
                when("another program on the port", ended, () => {
                    ask("a short one");
                    when("the refusal", ended, wentElsewhere);
                });
            });
        });
    }

    readonly property string long: "a long question " + "that goes on ".repeat(20) + "to its end"

    // Another program answers on the port than the one that was named.
    function wentElsewhere(): void {
        check("nothing went another way than it was said: " + JSON.stringify(search.detail), search.detail.state === "failed" && ids() === "again"
            && search.detail.message === "Nothing was sent, because it would go another way than it was said: Through socat, with test:1b");
        search.chooseDetailAction("again");
        check("the second of two quick Returns does not send it the new way", search.question === null && search.detail.state === "failed");
        search.runDetailAction("again");
        when("the same question", ended, () => {
            check("then it goes, and says where", search.detail.state === "done" && search.detail.subtitle === "Through socat, with test:1b");
            inAView();
        });
    }

    // The stand-in takes another name while a view is open, and Search has looked again since: the view has said the old way.
    function turned(name: string, then: var): void {
        const xhr = new XMLHttpRequest();
        xhr.open("POST", "http://127.0.0.1:11434/api/generate");
        xhr.send(JSON.stringify({prompt: "turn into " + name}));
        when("the stand-in's name " + name, () => xhr.readyState === XMLHttpRequest.DONE, () => {
            search.localModel.detector.invalidate();
            search.localModel.look();
            when("a look that finds " + name, () => search.localModel.by === name, then);
        });
    }

    // Fits in a row, but not after the name of its command.
    function near(): string {
        let text = "x";
        while (search.whole(search.mkText({what: "summarize", to: "", text: text}).title))
            text += " x";
        return text;
    }

    function inAView(): void {
        const near = root.near();
        check("the text alone fits in a row", search.whole(near));
        search.setQuery("summarize " + near);
        search.activate(search.items.find(i => i.kind === "text"), false);
        check("the view says where the text goes: " + search.detail.subtitle, search.detail.subtitle === "Through socat, with test:1b");
        turned("ssh", () => {
            search.runDetailAction(search.detail.actions[0].id);
            when("the refusal of what an open view sends", ended, () => {
                check("nor from a view that was open: " + JSON.stringify(search.detail), search.detail.state === "failed" && ids() === "again"
                    && search.detail.message === "Nothing was sent, because it would go another way than it was said: Through ssh, with test:1b");
                check("every open view says the new way: " + JSON.stringify(search.details), search.details.length === 2 && search.details.every(l => l.subtitle === "Through ssh, with test:1b"));
                search.runDetailAction("again");
                check("the new way: read whole again first", search.detail.state === "done" && search.detail.text === near && /^send-/.test(ids()));
                search.runDetailAction(search.detail.actions[0].id);
                when("the summary", ended, () => {
                    check("then it goes", search.detail.state === "done" && search.detail.subtitle === "Through ssh, with test:1b");
                    aboutTheScreen();
                });
            });
        });
    }

    // A long question about a text that is on the screen: the row cuts it, so it is read whole first too.
    function aboutTheScreen(): void {
        const about = search.screenText;
        search.setQuery("");
        about.text = "Words of the screen";
        about.shown({id: about.textId, title: "Text on the Screen", subtitle: about.place, text: about.text, message: "", actions: about.actions()});
        search.setQuery(root.long);
        search.detailSince = 0; // the text was read
        search.activate(search.items.find(i => i.kind === "about"), false);
        check("a long question about the screen is shown whole first: " + JSON.stringify(search.detail), search.detail.text === root.long && ids() === "send");
        turned("socat", () => {
            search.runDetailAction("send");
            when("the refusal of what waited for Send", ended, () => {
                check("it does not go another way either: " + search.detail.state, search.detail.id === about.answerId && search.detail.state === "failed");
                search.leaveDetail();
                check("and the way is said anew beside Send: " + JSON.stringify(search.detail), ids() === "send" && search.detail.subtitle === "Not sent yet"
                    && search.detail.message === "Through socat, with test:1b. Nothing is sent before you choose Send.");
                search.runDetailAction("send");
                when("the answer about the screen", ended, () => {
                    check("and goes when it is chosen", search.detail.id === about.answerId && search.detail.state === "done");
                    check("a sentence for the actions too: " + search.detail.title, search.readFirst("open " + root.long, () => {}) && search.detail.text === "open " + root.long && ids() === "send");
                    finish();
                });
            });
        });
    }

    Component.onCompleted: {
        if (Quickshell.env("ASK_PART") === "passed") {
            passedOn();
            return;
        }
        if (Quickshell.env("ASK_PART") === "measured") {
            measured();
            return;
        }
        check("no model before a look", search.localModel.model === "");
        check("Settings hears that it is looking", JSON.parse(search.ipc.localModels()).state === "looking");
        search.show("");
        search.setQuery("zqx lake");
        check("no row without a model", root.rows.length === 0 && root.none);
        when("the model", () => search.localModel.model !== "", offered);
    }

    function offered(): void {
        check("the local model, not the cloud one", search.localModel.model === "test:1b");
        check("Settings hears which models: " + search.ipc.localModels(), search.ipc.localModels() === '{"state":"present","models":[{"name":"test:1b","size":2000000000,"say":false},{"name":"vision:1b","size":2000000000,"say":false}],"sayWith":"qwen3.5:4b","other":false,"omarchy":false,"by":""}');
        const row = root.rows[0];
        check("the row joins the results", root.rows.length === 1 && row.kind === "ask" && row.title === "zqx lake");
        check("the row says where it goes", row.subtitle.startsWith("On this computer") && row.subtitle.indexOf("test:1b") >= 0);
        check("it is not chosen for the person", search.selected === -1);
        check("it does not hide that nothing was found", root.none);
        search.activateSelected(false);
        check("Return right after typing asks nothing", search.detail === null);
        search.move(1);
        check("Down chooses it", search.selected === 0);
        // An app installed or removed meanwhile makes the rows again, and the choice stays (UA-06).
        Apps.listChanged();
        check("a change of the apps leaves the choice", search.selected === 0);
        search.setQuery("lock");
        check("last after the results, which are chosen", !root.none && search.items.length > 1 && search.items[search.items.length - 1].kind === "ask" && search.selected === 0);
        search.toggleFilter(search.chips[0] ?? "commands");
        check("a chip shows results only", search.items.every(i => i.kind !== "ask"));
        ask("  what is a lake?  ");
        check("it waits, with Stop", search.detail.state === "waiting" && ids() === "stop" && search.detail.title === "what is a lake?");
        when("an answer", ended, answered);
    }

    function answered(): void {
        check("the whole answer, its marks off: " + search.detail.text, search.detail.text === "Un lac est une étendue d’eau.");
        check("it is done", search.detail.state === "done");
        check("and says that a model can be wrong: " + search.detail.message, search.detail.message === "A model can be wrong.");
        check("Copy, and no Paste without a window: " + ids(), ids() === "copy");
        ask("slow one");
        when("its first words", () => search.detail.text !== "", () => {
            check("shown while it goes on", search.detail.state === "waiting" && search.detail.text === "Un lac");
            search.runDetailAction("stop");
            check("Stop keeps what came", search.detail.state === "done" && search.detail.text === "Un lac" && search.detail.message !== "" && ids() === "copy again");
            search.runDetailAction("again");
            check("Try Again asks the same", search.detail.state === "waiting" && search.detail.title === "slow one" && search.detail.text === "");
            when("the second try", () => search.detail.text !== "", closing);
        });
    }

    function closing(): void {
        search.hide();
        check("closing Search ends the question", search.question === null);
        ask("slow two");
        when("words before a new query", () => search.detail.text !== "", () => {
            search.setQuery("slow twos");
            check("typing ends it", search.question === null && search.detail === null);
            ask("slow three");
            when("words before a lock", () => search.detail.text !== "", () => {
                search.closeForLock();
                check("a lock ends it and forgets it", search.question === null && search.detail === null && search.askedText === "" && search.query === "");
                ask("redirect me");
                when("the end of a redirect", ended, redirected);
            });
        });
    }

    function redirected(): void {
        check("a redirect is no answer", search.detail.state === "failed" && search.detail.text === "" && ids() === "again");
        ask("memory please");
        when("an error", ended, () => {
            check("the reason in our words: " + search.detail.message, search.detail.state === "failed" && search.detail.message.indexOf("memory") >= 0 && search.detail.message.indexOf("GiB") < 0);
            ask("cut here");
            when("an interruption", ended, () => {
                check("what came is kept", search.detail.state === "failed" && search.detail.text === "Un lac" && ids() === "copy again");
                reasoning();
            });
        });
    }

    // A model that reasons before it answers: it is told not to (audit of 2026-12-30, IA-01), and one that filled its room without a word of an answer gave none (IA-03).
    function reasoning(): void {
        ask("reason about a lake");
        when("an answer without a reasoning", ended, () => {
            check("it answers at once: " + JSON.stringify(search.detail), search.detail.state === "done" && search.detail.text === "Un lac est une étendue d’eau." && ids() === "copy");
            ask("never stops reasoning");
            when("the end of a reasoning", ended, () => {
                check("no answer is said as none, not as the start of one: " + JSON.stringify(search.detail), search.detail.state === "failed" && search.detail.text === ""
                    && search.detail.message === "The model gave no answer" && ids() === "again");
                ask("a tale of a lake");
                when("an answer that fills the room", ended, () => {
                    check("the start of an answer is said as one: " + JSON.stringify(search.detail), search.detail.state === "done" && search.detail.text === "Un lac sans"
                        && search.detail.message === "The answer is too long: this is its start" && ids() === "copy");
                    turnedOff();
                });
            });
        });
    }

    function turnedOff(): void {
        search.localModel.enabled = false;
        search.setQuery("zqx off");
        check("turned off: no row", root.rows.length === 0);
        check("Settings hears that it is off", search.ipc.localModels() === '{"state":"off","models":[],"sayWith":"qwen3.5:4b","other":false,"omarchy":false,"by":""}');
        finish();
    }

    // Ollama has a model that passed Say's measure, after others by name (audit of 2026-12-30, IA-04).
    function measured(): void {
        search.show("");
        when("the models", () => search.localModel.model !== "", () => {
            check("without a choice, the one that passed Say's measure: " + search.localModel.model, search.localModel.model === "qwen3.5:4b");
            search.setQuery("dark mode and Files on the left");
            check("so Say is there: " + root.rows.map(i => i.kind).join(" "), root.rows.some(i => i.kind === "say"));
            search.localModel.wanted = "able:1b";
            check("the person's choice comes first: " + search.localModel.model, search.localModel.model === "able:1b");
            search.localModel.wanted = "gone:1b";
            check("a choice that was removed is none: " + search.localModel.model, search.localModel.model === "qwen3.5:4b");
            finish();
        });
    }
}
