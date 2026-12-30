pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import Quickshell
import qs.jose
import qs.search
import qs.services

// José's panel (docs/specs/jose.md, "The panel"), offscreen, at the size it has on a 1366 x 768 display (scripts/dev/test.sh: `qs -p tests/shell/jose_panel`,
// `dev-session` marker; prints "jose-panel: PASS" or the failures). The models are said to be there, none is asked: what the panel shows of an exchange is put in Jose
// itself (what José does with a real answer is tests/shell/search_ask.sh and search_say.sh). JOSE_SHOTS=DIR writes a picture of each step, in the appearance of the settings.
ShellRoot {
    id: root

    property var failures: []
    property int at: 0
    property bool shooting: false
    readonly property string shots: Quickshell.env("JOSE_SHOTS") ?? ""

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures.push(name);
    }

    function named(name: string, from: Item): Item {
        const items = [from ?? panel];
        while (items.length > 0) {
            const item = items.pop();
            if (item.objectName === name)
                return item;
            for (const c of item.children)
                items.push(c);
        }
        return null;
    }

    function visibleText(name: string): string {
        const item = root.named(name, null);
        return item !== null && item.visible ? item.text : "";
    }

    function exchange(over: var): var {
        return Object.assign({asked: "What is a lake?", given: null, act: false, to: "", at: "local", by: "", place: Jose.place, state: "done", text: "A lake is still water, with land around it.",
            message: Jose.place + ". A model can be wrong.", actions: [{id: "copy", text: "Copy"}], sent: "What is a lake?", kind: "typed", body: "What is a lake?"}, over);
    }

    readonly property string long: "A lake is a large body of still water with land around it. Rain, rivers and melting snow fill it. ".repeat(18)

    // Each step: what it sets, then, once drawn, what it checks.
    readonly property var steps: [
        {name: "nobody", set: () => {}, look: () => {
            root.check("without a model it says why: " + root.visibleText("joseNobody"), root.visibleText("joseNobody").indexOf("needs a model") > 0);
            root.check("and leads to Settings", root.named("joseSettings", null).visible && !root.named("joseAsk", null).visible);
            root.check("the field cannot be typed in", !root.named("joseField", null).enabled);
        }},
        {name: "empty", set: () => {
            Models.local.found = {state: "present", models: ["llama3.2:3b"], readers: [], sizes: {"llama3.2:3b": 2000000000}};
        }, look: () => {
            root.check("one model: its name, and no choice", root.visibleText("joseName") === "llama3.2:3b" && !root.named("joseWho", null).visible);
            root.check("where a question goes is under the field: " + root.visibleText("joseWhere"), root.visibleText("joseWhere") === "On this computer, with llama3.2:3b");
            root.check("the field has the keyboard", root.named("joseField", null).editor.activeFocus);
            root.check("Ask waits for a question", !root.named("joseAsk", null).enabled);
            root.check("nothing was said, so nothing is new", !root.named("joseNew", null).visible);
            root.check("it is short (" + panel.height + ")", panel.height < 200);
        }},
        {name: "two", set: () => {
            Models.claude.enabled = true;
            Models.claude.state = "ready";
            Jose.draft = "What is a lake?";
        }, look: () => {
            const who = root.named("joseWho", null);
            root.check("two places: a choice, this computer first", who.visible && Jose.choices.map(c => c.name).join() === "llama3.2:3b,Claude" && Jose.to === "");
            root.check("what is typed is in the field", root.named("joseField", null).text === "What is a lake?" && root.named("joseAsk", null).enabled);
            Jose.choose("claude");
            root.check("the choice changes what is said under the field: " + root.visibleText("joseWhere"), root.visibleText("joseWhere") === "Sent to Anthropic, with Claude");
            Jose.submit();
            root.check("a Return as the place changes sends nothing", Jose.last === null);
        }},
        {name: "waiting", set: () => {
            Jose.choose("");
            Jose.draft = "";
            Jose.last = root.exchange({state: "waiting", text: "", message: "Waiting for an answer…", actions: [{id: "stop", text: "Stop"}]});
        }, look: () => {
            root.check("the horizon line, never alone", root.named("joseLine", null).visible && root.visibleText("joseMessage") === "Waiting for an answer…");
            root.check("Stop", root.named("joseButton0", null).text === "Stop");
            root.check("the place cannot change meanwhile", !root.named("joseWho", null).enabled);
        }},
        {name: "answer", set: () => {
            Jose.past = [root.exchange({})];
            Jose.last = root.exchange({asked: "And why is it blue?", text: "It mirrors the sky, and water takes a little of the red out of the light.", sent: "And why is it blue?"});
        }, look: () => {
            root.check("both are there", said().height > 0 && root.visibleText("joseAsked") === "And why is it blue?");
            root.check("the line is gone", !root.named("joseLine", null).visible);
            root.check("what goes along is said: " + root.visibleText("joseWhere"), root.visibleText("joseWhere") === "On this computer, with llama3.2:3b. 2 earlier questions and their answers go with this one");
            root.check("a new conversation can start", root.named("joseNew", null).visible);
        }},
        {name: "given", set: () => {
            Jose.given = {kind: "given", text: root.long, name: "Selected text", words: 252, start: "A lake is a large body of still water with land around it. Rain, rivers and…"};
        }, look: () => {
            const row = root.named("joseGiven", null);
            root.check("the text that goes with the question has its row", row.visible && root.named("joseDropGiven", row).visible);
        }},
        {name: "review", set: () => {
            Jose.choose("claude");
            Jose.given = null;
            Jose.last = root.exchange({asked: "make it shorter", given: {name: "Selected text", words: 252, text: root.long}, state: "review", text: root.long, at: "claude", to: "claude",
                message: Models.unsent(Models.claude, ""), actions: [{id: "send", text: "Send to Anthropic"}]});
        }, look: () => {
            const talk = root.named("joseTalk", null);
            root.check("the whole text is there to be read", root.visibleText("joseText") === root.long);
            root.check("a long one scrolls, and the panel stays on the display (" + panel.height + ")", talk.contentHeight > talk.height && panel.height <= Tokens.josePanelMaxHeight && panel.height + Tokens.menubarHeight <= 768);
            root.check("with Send in view", root.named("joseButton0", null).mapToItem(panel, 0, 0).y < panel.height - Tokens.josePadding);
            root.check("Send names who gets it", root.named("joseButton0", null).text === "Send to Anthropic");
        }},
        {name: "list", set: () => {
            Jose.choose("");
            Jose.past = [];
            Jose.last = root.exchange({asked: "work mode: dark, Files on the left", act: true, text: "• Dark Appearance\n• Move Files: Left", message: "Nothing has changed yet.", actions: [{id: "run", text: "Run"}]});
        }, look: () => {
            root.check("the list, then Run", root.visibleText("joseText").startsWith("• Dark") && root.named("joseButton0", null).text === "Run" && root.named("joseButton0", null).primary);
            root.check("a list is no part of a conversation", Jose.turns.length === 0);
        }},
        {name: "failed", set: () => {
            Jose.last = root.exchange({state: "failed", text: "", message: "Ollama isn’t running on this computer any more", actions: [{id: "again", text: "Try Again"}]});
        }, look: () => {
            root.check("a failure is an alert", root.named("joseMessage", null).Accessible.role === Accessible.AlertMessage);
        }}
    ]

    function said(): Item {
        return root.named("joseLast", null);
    }

    // As shell.qml does: the appearance of the settings is the one drawn.
    Binding {
        target: Appearance
        property: "dark"
        value: Settings.dark
    }

    FloatingWindow {
        implicitWidth: 1366
        implicitHeight: 768
        color: Appearance.colors.windowBackground

        JosePanel {
            id: panel
            x: 400
            y: Tokens.menubarHeight
        }
    }

    function shoot(name: string, then: var): void {
        if (root.shots === "") {
            then();
            return;
        }
        root.shooting = true;
        panel.grabToImage(result => {
            result.saveToFile(root.shots + "/" + root.at + "-" + name + ".png");
            root.shooting = false;
            then();
        }, Qt.size(panel.width * 2, panel.height * 2));
    }

    Timer {
        interval: 120
        repeat: true
        running: true
        property bool set: false
        onTriggered: {
            if (root.shooting)
                return;
            const step = root.steps[root.at];
            if (step === undefined) {
                stop();
                console.info(root.failures.length === 0 ? "jose-panel: PASS" : "jose-panel: FAIL " + root.failures.join("; "));
                Qt.quit();
                return;
            }
            if (!set) {
                step.set();
                set = true;
                return;
            }
            step.look();
            root.shoot(step.name, () => {
                set = false;
                root.at++;
            });
        }
    }
}
