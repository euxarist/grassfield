pragma ComponentBehavior: Bound
pragma Singleton
import qs.platform
import qs.lib
import qs.search
import qs.services
import QtQuick
import Quickshell
import "../search/Steps.js" as StepsJs
import "Tools.js" as Tools

// The person's agreement to what an agent asks (ADR-0094 D-5, docs/specs/act.md section 3): the shell shows its own request
// (shell/overlay/AgentRequestPanel.qml, popup kind "agentRequest"), one at a time, before the first change; only what the person answers
// there gives an agreement, for once or until the channel ends. No IPC function does, but a dev session's hook. While an agreement lasts, In
// Progress shows it with Stop. A change goes through Steps.apply, as the rows of Search.
// The texts name their context: a function called from a control of Grassfield.Ui would take the control's (docs/specs/i18n.md).
Singleton {
    id: root

    // What waits for the person: {channel, asked, step (null for the list of windows), title}, or null.
    property var current: null
    readonly property string kind: "agentRequest"
    // No answer in this time is a refusal.
    property int waitMs: 30000
    // After a refusal no program is asked for: all are refused without a request, but those the person agreed to. Whoever asks can open a new channel
    // under another name. Each refusal makes that time longer, until the person allows something, an hour has passed without one, or the switch in
    // Settings is turned off. In the milliseconds of `clock`: setting the computer's time changes nothing.
    property double refusedUntil: 0
    property int refusals: 0
    // The channels that the person refused in that time: they are told so. The others are told that the person is not asked for now.
    property var refused: []
    readonly property ElapsedTimer clock: ElapsedTimer {}
    // The time between two changes of what the whole screen looks like, agreed or not: the light and dark, and Night Light. More often than three
    // times a second, such a change can harm (WCAG 2.3.1).
    readonly property int screenMs: 1000
    property double screenAt: -screenMs
    // The requests taken away by the programs that made them since the person last answered one. From the second, each counts as a refusal, or a
    // program would ask without end by giving up just in time.
    property int givenUp: 0

    // What a call of `channel` gives: an object (the answer), a word (a refusal), or null (the person is asked; `channel` is answered later).
    function ask(channel: var, asked: var): var {
        // A password may be typed: nothing comes over it, and nothing changes behind it.
        if (root.sheetOpen)
            return "later";
        const tool = Tools.find(asked.tool);
        let step = null;
        let title = qsTranslate("Agreement", "See the List of Open Windows");
        if (asked.tool !== "list_windows") {
            if (tool.window && root.windowOf(channel, asked) === null)
                return "window";
            const address = tool.window ? channel.handles[asked.args.window].address : "";
            step = Tools.step(asked.tool, asked.args, address, Steps.state({
                action: "volume"
            }));
            if (!Steps.available(step.action))
                return "unavailable";
            if (tool.states && StepsJs.holds(step, Steps.state(step)))
                return {done: true, changed: false};
            const app = tool.window ? Steps.appOf(Steps.windows.toplevelByAddress(address)) : "";
            title = root.describe(app !== "" && step.action !== "arrange" ? {action: step.action, value: step.value, app: app} : step);
        }
        if (channel.agreed)
            return root.run(channel, asked, step);
        if (root.clock.elapsedMs() < root.refusedUntil)
            return root.refused.indexOf(channel) >= 0 ? "declined" : "paused";
        // Never in the place of what the person has open, nor over the field they type in: a space would answer it unread.
        if (root.current !== null || Popups.kind !== "" || SessionState.attention)
            return "later";
        root.current = {channel: channel, asked: asked, step: step, title: title};
        Popups.openCentered(root.kind, {}, "");
        if (Popups.kind !== root.kind) {
            root.current = null;
            return "later";
        }
        wait.restart();
        return null;
    }

    // The person's answer: "no", "once" or "session" (until the channel ends).
    function answer(what: string): void {
        const c = root.current;
        if (c === null)
            return;
        root.finish();
        root.givenUp = 0;
        if (what !== "once" && what !== "session") {
            root.refuse(c, "declined");
            return;
        }
        root.refusals = 0;
        if (what === "session") {
            c.channel.agreed = true;
            root.publish(c.channel);
        }
        // The window may have closed while the person read, and another have its address.
        const gone = Tools.find(c.asked.tool).window && root.windowOf(c.channel, c.asked) === null;
        c.channel.answerLater(c.asked, gone ? "window" : root.run(c.channel, c.asked, c.step));
    }

    // The window of the handle that `asked` names, while it is open and still of the app it had when the handle was given; else null. The window
    // itself: another one of the same app can have its address the moment it closed.
    function windowOf(channel: var, asked: var): var {
        const known = channel.handles[asked.args.window];
        const top = known !== undefined ? Steps.windows.toplevelByAddress(known.address) : null;
        return top !== null && top === known.top && Steps.appOf(top) === known.app ? top : null;
    }

    // "declined" by the person, or "unanswered".
    function refuse(c: var, why: string): void {
        root.hold(why === "declined" ? c.channel : null);
        root.log(c.channel, c.asked, why);
        c.channel.answerLater(c.asked, why);
    }

    // No program is asked for, for a while; `channel`: the one the person refused, or null.
    function hold(channel: var): void {
        const now = root.clock.elapsedMs();
        root.refused = (now < root.refusedUntil ? root.refused : []).concat(channel !== null ? [channel] : []);
        root.refusals = now - root.refusedUntil > 3600000 ? 1 : root.refusals + 1;
        root.refusedUntil = now + Tools.refusedMs(root.refusals);
    }

    // Nothing was refused: the switch in Settings was turned off.
    function forget(): void {
        root.refusedUntil = 0;
        root.refusals = 0;
        root.givenUp = 0;
        root.refused = [];
    }

    // A sheet that asks for a password is open, or its keys may still come: the request goes, unanswered, and can be asked again.
    readonly property bool sheetOpen: SessionState.securityKeyboard || SessionState.authorizing
    onSheetOpenChanged: {
        const c = root.current;
        if (!root.sheetOpen || c === null)
            return;
        root.finish();
        c.channel.answerLater(c.asked, "later");
    }

    // The request leaves the screen.
    function finish(): void {
        root.current = null;
        wait.stop();
        if (Popups.kind === root.kind)
            Popups.close();
    }

    // `channel` ended: its request goes, and its agreement.
    function ended(channel: var): void {
        if (root.current !== null && root.current.channel === channel)
            root.giveUp();
        root.withdraw(channel);
    }

    // The program gives its request up: whether it was on the screen, which it then leaves.
    function cancelled(channel: var, n: int): bool {
        if (root.current === null || root.current.channel !== channel || root.current.asked.n !== n)
            return false;
        root.giveUp();
        return true;
    }

    function giveUp(): void {
        root.finish();
        if (++root.givenUp > 1)
            root.hold(null);
    }

    function run(channel: var, asked: var, step: var): var {
        const screen = step !== null && (step.action === "appearance" || step.action === "nightlight");
        if (screen && root.clock.elapsedMs() - root.screenAt < root.screenMs)
            return "often";
        // As the volume keys: up gives a muted output its sound back, down leaves it silent.
        const done = step === null || Steps.apply(step, asked.args.direction !== "down");
        root.log(channel, asked, done ? "done" : "failed");
        if (!done)
            return "failed";
        if (screen)
            root.screenAt = root.clock.elapsedMs();
        return step === null ? {windows: root.list(channel)} : {done: true, changed: true};
    }

    // One line per change or refusal: the tool, who asked by its own word, what became of it. Never a window or its app.
    function log(channel: var, asked: var, what: string): void {
        console.info("grassfield: agent " + JSON.stringify(channel.name) + " " + asked.tool + ": " + what);
    }

    // The windows, by application and display only: a title names documents (D-4).
    function list(channel: var): var {
        const all = (Steps.windows.toplevels ? Steps.windows.toplevels.values : []).map(t => ({
                    top: t,
                    address: Steps.windows.addressOf(t),
                    id: Steps.appOf(t),
                    app: Apps.nameFor(Steps.appOf(t)),
                    display: t.workspace?.monitor?.name ?? null
                })).filter(w => w.address !== "" && w.app !== "");
        channel.handles = Tools.handles(channel.handles, all.map(w => ({address: w.address, app: w.id, top: w.top})), Math.random);
        const handleOf = a => Object.keys(channel.handles).find(h => channel.handles[h].address === a);
        return all.map(w => ({window: handleOf(w.address), app: w.app, display: w.display}));
    }

    // The entry of In Progress. The shell's own: published by grassfield-mcp, it would carry the terminal's name (ADR-0052 D2).
    function publish(channel: var): void {
        channel.entry = MenuBridge.showOwn({
            title: qsTranslate("Agreement", "An agent can change this desktop"),
            subtitle: root.who(channel.name),
            actions: [
                {
                    id: "stop",
                    label: qsTranslate("Agreement", "Stop")
                }
            ]
        }, () => root.stop(channel));
    }

    function withdraw(channel: var): void {
        channel.agreed = false;
        if (channel.entry !== "")
            MenuBridge.endOwn(channel.entry);
        channel.entry = "";
    }

    function stop(channel: var): void {
        root.withdraw(channel);
        root.hold(channel);
        console.info("grassfield: agent " + JSON.stringify(channel.name) + ": stopped by the person");
    }

    function who(name: string): string {
        return name !== "" ? qsTranslate("Agreement", "A program that calls itself “%1”").arg(name) : qsTranslate("Agreement", "A program that gives no name");
    }

    Timer {
        id: wait
        interval: root.waitMs
        onTriggered: {
            const c = root.current;
            if (c === null)
                return;
            root.finish();
            root.refuse(c, "unanswered");
        }
    }

    // Another popup took the request's place, or it closed another way: a refusal.
    Connections {
        target: Popups
        function onKindChanged(): void {
            if (root.current !== null && Popups.kind !== root.kind)
                root.answer("no");
        }
    }

    // What a step does, in the words of its row in Search. Made for one sentence: it follows every state of the rows while it lives.
    function describe(step: var): string {
        const words = wordsComponent.createObject(root) as BuiltinCommands;
        const text = words.describe(step);
        words.destroy();
        return text;
    }

    Component {
        id: wordsComponent
        BuiltinCommands {}
    }
}
