import QtQuick
import Quickshell
import Grassfield.Ui
import "Ask.js" as Ask
import "Details.js" as Details
import "Models.js" as Logic

// One question at a time, put to a model or to a service (Models.qml; ADR-0113 D-2). Whoever asks has one of these: a new question, `drop` and the end of its owner
// each end the one that goes on, and nothing it still sends is read.
Scope {
    id: root

    // The question being answered: {handle, answer, shown(text), ended(why, text, answer)}, null when none is.
    property var question: null
    readonly property bool busy: question !== null
    // What held Ollama's port when the person was told where the last one goes (LocalModel.by): it goes that way or not at all (LocalModel.js, "moved").
    property string by: ""

    // Nothing was sent, for it would have gone another way than was said.
    signal moved

    // Puts `request` to the model of this computer, or its text alone to `request.service` (an AskService): {kind (Models.js), text, by (what the person was told), and what
    // LocalModel.js `ask` takes}. `shown(text)` as the answer comes, `ended(why, text, answer)` once: how it ended (Models.endText says it), the text as it is read and the answer
    // as it came, without its reasoning (Ask.said). A text that may not go there ends as "refused".
    function put(request: var, shown: var, ended: var): void {
        const q = {handle: null, answer: "", shown: shown, ended: ended};
        root.drop();
        root.question = q;
        root.by = request.by ?? Models.local.by;
        const service = request.service ?? null;
        if (!Logic.allows(request.kind, service !== null ? service.service.id : "", root.by)) {
            root.end("refused");
            return;
        }
        const on = {
            piece: piece => {
                if (root.question !== q)
                    return;
                q.answer += piece;
                if (q.answer.length > Details.MAX_TEXT)
                    root.end("long");
                else if (!paint.running)
                    paint.start();
            },
            end: why => {
                if (root.question === q)
                    root.end(why);
            }
        };
        const handle = service !== null ? service.ask(request.text, on) : Models.local.ask(Object.assign({}, request, {by: root.by}), on);
        // It may have ended at once (Ollama gone since the row was drawn).
        if (root.question === q)
            q.handle = handle;
    }

    // Ends the question without a word.
    function drop(): void {
        const q = root.question;
        root.question = null;
        paint.stop();
        if (q !== null && q.handle !== null)
            q.handle.stop();
    }

    // The person stops it: what came is kept.
    function stop(): void {
        if (root.question !== null && root.question.handle !== null)
            root.question.handle.stop();
    }

    // The answer ended, `why` as LocalModel.js says it, or "long" (more than a view holds).
    function end(why: string): void {
        const answer = root.question.answer;
        const ended = root.question.ended;
        root.drop();
        if (why === "moved")
            root.moved();
        ended(why, Ask.shown(answer), Ask.said(answer));
    }

    // The words of the answer come one by one: they are drawn a few times a second, not each time.
    Timer {
        id: paint
        interval: Tokens.motionFast
        onTriggered: {
            const text = root.question !== null ? Ask.shown(root.question.answer, true) : "";
            if (text !== "")
                root.question.shown(text);
        }
    }

    Component.onDestruction: root.drop()
}
