pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import Quickshell
import Quickshell.Io
import qs.jose
import qs.search
import qs.services

// "Ask José…" from an app, on the REAL Jose, his panel, FileText and curl, against stand-ins for Ollama, the confined reader, wl-paste and wl-copy (tests/shell/jose_apps.sh). Prints
// "jose-apps: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var until: null
    property string waited: ""
    property int ticks: 0
    readonly property JosePanel panel: loader.item as JosePanel

    function check(name: string, ok: bool): void {
        if (!ok)
            failures.push(name);
    }

    function when(name: string, cond: var, then: var): void {
        waited = name;
        until = {cond: cond, then: then};
        ticks = 0;
    }

    function after(ms: int, then: var): void {
        const from = Date.now();
        when(ms + " ms", () => Date.now() - from >= ms, then);
    }

    function finish(): void {
        console.log(failures.length === 0 ? "jose-apps: PASS" : "jose-apps: FAIL " + failures.join("; "));
        Qt.exit(failures.length === 0 ? 0 : 1);
    }

    Timer {
        interval: 10
        repeat: true
        running: true
        onTriggered: {
            const u = root.until ?? {cond: () => false};
            if (++root.ticks > 800) {
                root.until = null;
                root.check("waited in vain for " + root.waited, false);
                root.finish();
            } else if (u.cond()) {
                root.until = null;
                u.then();
            }
        }
    }

    FloatingWindow {
        implicitWidth: 1366
        implicitHeight: 768

        Loader {
            id: loader
            active: Jose.open
            focus: true
            sourceComponent: JosePanel {}
        }
    }

    function named(name: string): var {
        const items = [root.panel];
        while (items.length > 0) {
            const item = items.pop();
            if (item.objectName === name)
                return item;
            for (const c of item.children)
                items.push(c);
        }
        return null;
    }

    readonly property string clip: Quickshell.env("GF_CLIP")

    Process {
        id: sh
    }

    function shell(command: string, then: var): void {
        sh.command = ["sh", "-c", command, "sh", root.clip];
        sh.running = true;
        when(command, () => !sh.running, then);
    }

    function select(text: string, types: string, then: var): void {
        sh.command = ["sh", "-c", "printf '%s' \"$2\" >\"$1/text\"; printf '%s' \"$3\" >\"$1/types\"", "sh", root.clip, text, types];
        sh.running = true;
        when("the selection", () => !sh.running, then);
    }

    readonly property string files: Quickshell.env("GRASSFIELD_SEARCH_ROOT") + "/Private Matters/"
    readonly property string plain: "text/plain;charset=utf-8\ntext/plain"

    // The panel over a window of `appId`, as Hyprland would name it (offscreen has none).
    function over(appId: string): void {
        Jose.front = "abc";
        Jose.frontAppId = appId;
        Clipboard.pasteTarget = "abc";
        Clipboard.pasteTargetClosed = false;
    }

    function ask(text: string, then: var): void {
        named("joseField").text = text;
        Jose.placeSince = 0;
        const before = Jose.last;
        Jose.submit();
        when("the answer to " + text, () => Jose.last !== before && Jose.last !== null && Jose.last.state !== "waiting", then);
    }

    function ids(): string {
        return Jose.last.actions.map(a => a.id).join(" ");
    }

    Component.onCompleted: when("the settings", () => Settings.loaded, aFile)

    function aFile(): void {
        Jose.askAbout("lease.pdf");
        check("a name alone is no file", !Jose.open);
        Jose.askAbout(root.files + "lease.pdf");
        check("the panel is there at once, with the file: " + named("joseGiven").visible, Jose.open && Jose.reading && Jose.given.name === "lease.pdf" && named("joseGiven").visible);
        named("joseField").text = "too early";
        Jose.placeSince = 0;
        Jose.submit();
        check("nothing is asked before it is read", Jose.last === null);
        named("joseField").text = "";
        when("the file and the model", () => !Jose.reading && Jose.able, () => {
            check("a long file says how it goes: " + named("joseGivenNote").text, Jose.given.words > 1000 && named("joseGivenNote").text.startsWith("Type a question") && !named("josePassages").visible && Jose.commands.length === 0);
            named("joseField").text = "cite it: what is the deposit";
            check("what goes with the question is shown: " + Jose.chosenTitle, Jose.chosen.how === "words" && named("josePassages").visible && Jose.chosenQuotes[0].text.indexOf("A deposit of 1 280 €") > 0 && Jose.chosenQuotes[0].head === "1 · Page 7");
            ask("cite it: what is the deposit", () => {
                check("the answer stands over the passage it cites: " + JSON.stringify(Jose.last.quotes), Jose.last.state === "done" && Jose.last.quotes.length === 1 && Jose.last.quotes[0].text.indexOf("A deposit of 1 280 €") > 0 && named("joseCited").visible);
                check("the file stays for the next question", Jose.ofFile && Jose.given.file !== null && Jose.turns.length === 1);
                ask("who keeps the hedge", () => {
                    check("the next one: " + Jose.last.turns, Jose.last.state === "done" && Jose.last.turns === 1);
                    named("joseField").erasedEmpty();
                    check("one key takes the file away", Jose.given === null && Jose.chosen === null);
                    Jose.clear();
                    Popups.close();
                    aShortOne();
                });
            });
        });
    }

    function aShortOne(): void {
        Jose.askAbout(root.files + "lease note.txt");
        when("the short file", () => !Jose.reading && Jose.able, () => {
            check("a short one goes whole, and can be summarized without a word: " + JSON.stringify(Jose.commands), named("joseGivenNote").text === "The whole file goes with your question." && named("joseCommands").visible
                && Jose.commands.map(c => c.what).join(" ") === "summarize improve explain");
            Jose.placeSince = 0;
            named("joseCommand_summarize").clicked();
            when("the summary", () => Jose.last !== null && Jose.last.state !== "waiting", () => {
                check("done: " + Jose.last.asked, Jose.last.state === "done" && Jose.last.asked === "Summarize" && Jose.last.quotes.length === 0);
                Jose.clear();
                Popups.close();
                refused();
            });
        });
    }

    function refused(): void {
        Jose.askAbout(root.files + "lease photo.png");
        check("a picture is no text: " + Jose.note, Jose.open && Jose.given === null && Jose.note === "This file holds no text that can be read here.");
        Popups.close();
        Jose.askAbout(root.files + "lease gone.md");
        when("the file that is gone", () => Jose.given === null, () => {
            check("said: " + Jose.note, Jose.note === "This file isn’t there any more.");
            Popups.close();
            select("cannot open shared object file", root.plain, terminal);
        });
    }

    function terminal(): void {
        Jose.askSelected();
        root.over("org.grassfield.Terminal");
        when("the error", () => Jose.given !== null, () => {
            root.over("org.grassfield.Terminal");
            check("an error is explained first: " + JSON.stringify(Jose.commands), Jose.given.kind === "given" && Jose.commands[0].what === "explain");
            Jose.given = null;
            ask("what uses the port 8080", () => {
                check("the command stands apart, and only its line can be pasted: " + ids(), ids() === "copyCommand pasteCommand copy" && Jose.last.command === "lsof -i :8080");
                // The answer has just come: the Return meant for something else pastes nothing.
                Jose.since = Date.now();
                Jose.run("pasteCommand");
                check("nothing is pasted at once", Jose.open && !Jose.copied);
                check("what does not show is not there: " + JSON.stringify(Jose.last.text), Jose.last.text === "$ lsof -i :8080\nIt says which program has that port.");
                Jose.run("copyCommand");
                when("the copy", () => Jose.copied, () => {
                    Jose.clear();
                    Popups.close();
                    elsewhere();
                });
            });
        });
    }

    function elsewhere(): void {
        // What was selected is the same as before: a menu asks for it all the same.
        Jose.askSelected();
        root.over("org.mozilla.firefox");
        when("the same text", () => Jose.given !== null, () => {
            Jose.given = null;
            root.over("org.mozilla.firefox");
            ask("what uses the port 8080 here", () => {
                check("outside a terminal the whole answer is copied or pasted: " + ids(), ids() === "copy paste" && Jose.last.command === "");
                // The panel folds, then opens over a terminal: the button is still there, and its lines would run at once.
                Popups.close();
                Jose.show();
                root.over("org.grassfield.Terminal");
                Jose.run("paste");
                check("nor there", Jose.open && !Jose.copied);
                Jose.since = 0;
                Jose.run("paste");
                when("the copy", () => Jose.copied, () => {
                    check("several lines are copied for a terminal, not pasted: " + Jose.last.message, Jose.open && Jose.last.message === "Copied, not pasted: this terminal would run its lines at once.");
                    Jose.clear();
                    Popups.close();
                    memo();
                });
            });
        });
    }

    function memo(): void {
        Jose.askSelected();
        Jose.frontAppId = "org.grassfield.Memos";
        when("the memo", () => Jose.given !== null, () => {
            check("a memo is the person’s own, for this computer alone", Jose.given.kind === "own" && Jose.able && Jose.choices.length === 1 && Jose.to === "");
            // Another program holds Ollama's port: the memo goes nowhere.
            const xhr = new XMLHttpRequest();
            xhr.open("POST", "http://127.0.0.1:11434/api/generate");
            xhr.send(JSON.stringify({prompt: "turn into ssh"}));
            when("the stand-in's name", () => xhr.readyState === XMLHttpRequest.DONE, () => {
                Models.local.detector.invalidate();
                Models.look();
                when("a look that finds it", () => Models.local.by === "ssh", passedOn);
            });
        });
    }

    function passedOn(): void {
        check("and nowhere when the port is another program’s: " + named("joseGivenNote").text, !Jose.able && named("joseGivenNote").text.startsWith("A memo or a message goes only"));
        named("joseField").text = "summarize it";
        Jose.placeSince = 0;
        Jose.ask();
        check("not even when it is asked", Jose.last === null);
        Jose.given = null;
        check("the rest still goes", Jose.able);
        finish();
    }
}
