pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import Quickshell
import Grassfield.Ui
import qs.agent
import qs.notifications
import qs.overlay
import qs.platform
import qs.services

// The request before an agent's change, as the person answers it (ADR-0094 D-5): the REAL panel (shell/overlay/AgentRequestPanel.qml) on
// the REAL Agreement, with real keys and clicks, in a plain window (the Overlay's needs a Wayland compositor).
//  - keys typed for another window when it appears answer nothing and move nothing, and start the wait again; Esc refuses at once;
//  - so do keys typed for another window later, with a Tab and a Return among them: the focus goes back to Don't Allow;
//  - Return and Space answer Don't Allow until the person moves the focus; Tab goes down the buttons as they are drawn, and round;
//  - a refusal holds for every agent, longer each time; a sheet that asks for a password is never covered, and takes a request away;
//  - the words: what will happen, who asks, and that a list of windows is one.
// Prints "agent-request: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var steps: []
    property int at: 0
    property var answers: []

    // What the channel of an agent is to Agreement (AgentLink.qml).
    component Agent: QtObject {
        property string name: "Claude Code"
        property var handles: ({})
        property bool agreed: false
        property string entry: ""

        function answerLater(asked: var, value: var): void {
            root.answers.push(value);
        }
    }
    Component {
        id: agentComponent
        Agent {}
    }
    property var agent: null

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures.push(name);
    }

    function step(then: var, wait: int): void {
        root.steps.push({then: then, wait: wait});
    }

    // A new agent asks for `tool`; the panel is made for it, as the Overlay does.
    function ask(tool: string, args: var): void {
        root.agent = agentComponent.createObject(root);
        root.answers = [];
        // The time after a refusal is over.
        Agreement.refusedUntil = Math.min(Agreement.refusedUntil, Agreement.clock.elapsedMs() - 1);
        Agreement.givenUp = 0;
        const said = Agreement.ask(root.agent, {n: 1, tool: tool, args: args});
        root.check(tool + ": the person is asked", said === null && Popups.kind === "agentRequest");
    }

    function button(what: string): Item {
        return holder.item === null ? null : (holder.item as AgentRequestPanel).buttons.find(b => b["answer"] === what) ?? null;
    }

    function focused(what: string): bool {
        return button(what) !== null && button(what).activeFocus;
    }

    Window {
        id: win

        visible: true
        width: 600
        height: 600

        Loader {
            id: holder

            focus: true
            active: Popups.kind === "agentRequest"
            sourceComponent: AgentRequestPanel {}
            onLoaded: item.forceActiveFocus()
        }
    }

    TestCase {
        id: keys
        name: "AgentRequest"
        when: false
    }

    function run(): void {
        const past = Tokens.panelAlertArmMs + 150;
        const off = {calm: "on"};

        step(() => {
            win.requestActivate();
            root.ask("set_calm", off);
        }, past - 300);
        step(() => {
            const panel = holder.item as AgentRequestPanel;
            root.check("the window is active", win.active);
            root.check("the words of the command", panel.title === "Turn Calm On");
            root.check("who asks, by its own word", panel.message.startsWith("A program that calls itself “Claude Code” asks for this change."));
            root.check("Don't Allow has the focus and is the default", root.focused("no") && root.button("no")["primary"] === true && root.button("once")["primary"] === false && root.button("session")["primary"] === false);
            // Typed for the window that was there before.
            keys.keyClick(Qt.Key_Tab);
            keys.keyClick(Qt.Key_Return);
            keys.keyClick(Qt.Key_A);
            root.check("typed at once: the focus stays", root.focused("no"));
            keys.mouseClick(root.button("once"));
            root.check("typed or clicked at once: no answer", root.answers.length === 0 && Agreement.current !== null);
            root.button("no").forceActiveFocus();
        }, past - 300);
        step(() => {
            keys.keyClick(Qt.Key_Space);
            root.check("a key starts the wait again", root.answers.length === 0 && Agreement.current !== null);
        }, past);
        step(() => {
            keys.keyClick(Qt.Key_Return);
            root.check("Return: not allowed", root.answers.join() === "declined" && !Notifications.calm && Agreement.current === null && Popups.kind === "");
            root.ask("set_calm", off);
        }, past);
        step(() => {
            keys.keyClick(Qt.Key_Space);
            root.check("Space: not allowed", root.answers.join() === "declined" && !Notifications.calm);
            root.ask("set_calm", off);
        }, 50);
        step(() => {
            keys.keyClick(Qt.Key_Escape);
            root.check("Esc at once: not allowed", root.answers.join() === "declined" && !Notifications.calm);
            root.ask("set_calm", off);
        }, past);
        step(() => {
            const order = [];
            for (let i = 0; i < 4; i++) {
                order.push(["no", "once", "session"].find(w => root.focused(w)));
                keys.keyClick(Qt.Key_Tab);
            }
            keys.keyClick(Qt.Key_Backtab, Qt.ShiftModifier);
            root.check("Tab goes round the buttons: " + order, order.join() === "no,once,session,no" && root.focused("no"));
            const y = w => root.button(w).mapToItem(null, 0, 0).y;
            root.check("as they are drawn, the default on top", y("no") < y("once") && y("once") < y("session"));
            keys.keyClick(Qt.Key_Tab);
        }, past);
        step(() => {
            keys.keyClick(Qt.Key_Return);
            root.check("Allow Once: done, and only once", root.answers.length === 1 && root.answers[0].changed === true && Notifications.calm && !root.agent.agreed);
            Notifications.setCalm(false);
            root.ask("set_calm", off);
        }, past);
        step(() => {
            keys.mouseClick(root.button("session"));
            root.check("Allow Until It Closes: done, and agreed", root.answers.length === 1 && Notifications.calm && root.agent.agreed && root.agent.entry !== "");
            const entry = root.agent.entry;
            MenuBridge.handleLine(JSON.stringify({type: "ongoing-end", id: entry}));
            root.check("its entry, with Stop, goes with the shell's word alone", MenuBridge.ongoing.items[entry] !== undefined);
            Agreement.ended(root.agent);
            root.check("until its end, and its entry goes", MenuBridge.ongoing.items[entry] === undefined);
            root.check("until its end", !root.agent.agreed && root.agent.entry === "");
            Notifications.setCalm(false);
            root.ask("list_windows", {});
        }, 50);
        step(() => {
            const panel = holder.item as AgentRequestPanel;
            root.check("a list of windows is said to be one", panel.title === "See the List of Open Windows" && panel.message.indexOf("never its title") > 0);
            Agreement.answer("no");
            root.ask("set_calm", off);
        }, past);
        // Typed for another window, any time after the panel showed.
        const typed = (name, list) => {
            for (const k of list)
                keys.keyClick(k);
            root.check(name + ": no answer, and the focus on Don't Allow", root.answers.length === 0 && Agreement.current !== null && !root.agent.agreed && root.focused("no"));
        };
        const path = [Qt.Key_S, Qt.Key_R, Qt.Key_C, Qt.Key_Slash, Qt.Key_M, Qt.Key_A];
        step(() => typed("src/ma, Tab, Return", path.concat([Qt.Key_Tab, Qt.Key_Return])), past);
        step(() => typed("src/ma, Tab, Tab, Space", path.concat([Qt.Key_Tab, Qt.Key_Tab, Qt.Key_Space])), past);
        step(() => typed("Tab, Return", [Qt.Key_Tab, Qt.Key_Return]), past);
        step(() => typed("Tab, Tab, Return", [Qt.Key_Tab, Qt.Key_Tab, Qt.Key_Return]), past);
        step(() => typed("Up, Tab, Space", [Qt.Key_Up, Qt.Key_Tab, Qt.Key_Space]), past);
        step(() => {
            keys.keyClick(Qt.Key_Tab);
            root.check("a Tab alone moves the focus", root.focused("once"));
        }, past);
        step(() => {
            typed("on Allow Once, then ls and Return", [Qt.Key_L, Qt.Key_S, Qt.Key_Return]);
            keys.keyClick(Qt.Key_Tab);
            root.check("nothing moves until the time has passed again", root.focused("no"));
        }, past);
        step(() => {
            keys.keyClick(Qt.Key_Tab);
            keys.keyClick(Qt.Key_Tab);
        }, past);
        step(() => {
            keys.keyClick(Qt.Key_Shift);
            keys.keyClick(Qt.Key_Backtab, Qt.ShiftModifier);
            root.check("Shift is the start of a key, not another one", root.focused("once"));
            Agreement.answer("no");
        }, 1);
        // A refusal holds for every program.
        step(() => {
            const other = agentComponent.createObject(root, {name: "Other"});
            const call = {n: 1, tool: "set_calm", args: off};
            const wait = () => Math.round((Agreement.refusedUntil - Agreement.clock.elapsedMs()) / 1000);
            Agreement.refusals = 0;
            root.ask("set_calm", off);
            Agreement.answer("no");
            const first = wait();
            root.check("refused: no other program is asked for, and it is not told it was refused", Agreement.ask(other, call) === "paused" && Agreement.ask(root.agent, call) === "declined" && Agreement.current === null);
            root.ask("set_calm", off);
            Agreement.answer("no");
            root.check("longer after each refusal: " + [first, wait()], first === 30 && wait() === 60);
            root.ask("set_calm", off);
            Agreement.answer("session");
            root.check("an agreement ends that", Agreement.refusals === 0 && root.agent.agreed);
            Notifications.setCalm(false);
            Agreement.stop(root.agent);
            root.check("Stop is a refusal", Agreement.ask(root.agent, call) === "declined" && Agreement.ask(other, call) === "paused" && wait() === 30);
            // No answer in time refuses nothing, but no program is asked for either.
            root.ask("set_calm", off);
            Agreement.refuse(Agreement.current, "unanswered");
            Agreement.finish();
            root.check("unanswered: not asked for now", Agreement.ask(root.agent, call) === "paused" && Agreement.ask(other, call) === "paused");
            Agreement.forget();
            root.check("all that is forgotten when the switch goes off", Agreement.ask(other, call) === null);
            Agreement.finish();
            // A program that gives up just before the person answers, again and again.
            root.ask("set_calm", off);
            Agreement.ended(root.agent);
            root.check("one request given up: the next is asked", Agreement.ask(other, call) === null);
            root.check("and goes when it is given up", !Agreement.cancelled(other, 2) && Agreement.cancelled(other, 1) && Agreement.current === null && Popups.kind === "");
            root.check("two in a row: no program is asked for a while", Agreement.ask(other, call) === "paused");
        }, 1);
        // A password is being typed, or may be.
        step(() => {
            for (const sheet of ["authorizing", "securityKeyboard"]) {
                SessionState[sheet] = true;
                Agreement.refusedUntil = 0;
                const other = agentComponent.createObject(root, {agreed: sheet === "authorizing"});
                root.check(sheet + ": later, agreed or not", Agreement.ask(other, {n: 1, tool: "set_calm", args: off}) === "later" && Popups.kind === "" && !Notifications.calm);
                SessionState[sheet] = false;
                root.ask("set_calm", off);
                SessionState[sheet] = true;
                root.check(sheet + ": a request on the screen goes", root.answers.join() === "later" && Agreement.current === null && Popups.kind === "" && Agreement.refusedUntil === 0);
                SessionState[sheet] = false;
            }
        }, 1);
    }

    // A step that threw starts no other.
    Timer {
        interval: 20000
        running: true
        onTriggered: {
            console.log("agent-request: FAIL stopped at step " + root.at + "; " + root.failures.join("; "));
            Qt.exit(1);
        }
    }

    Timer {
        id: runner

        interval: 300
        running: true
        onTriggered: {
            if (root.steps.length === 0)
                root.run();
            if (root.at >= root.steps.length) {
                console.log(root.failures.length === 0 ? "agent-request: PASS" : "agent-request: FAIL " + root.failures.join("; "));
                Qt.exit(root.failures.length === 0 ? 0 : 1);
                return;
            }
            const s = root.steps[root.at++];
            s.then();
            runner.interval = s.wait;
            runner.start();
        }
    }
}
