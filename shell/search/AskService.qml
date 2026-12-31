pragma ComponentBehavior: Bound
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import "AskService.js" as Services

// One service a question can be sent to, through the person's own agent (ADR-0094 D-2 and D-3; docs/specs/ask-services.md). Off until the person turns
// it on in Settings: off, the agent is not run, only looked for when Settings asks. The shell never starts the agent: packaging/bin/grassfield-ask does,
// and says what it answers.
Scope {
    id: root

    // One of AskService.js SERVICES.
    required property var service
    // Settings > Search > Ask.
    property bool enabled: false

    // A dev session asks no service, but for the helper a test names (GRASSFIELD_ASK_AGENT): a question typed in a test must not reach the owner's account.
    readonly property string tool: Mode.dev ? Mode.devValue("ASK_AGENT") : "/usr/lib/grassfield/grassfield-ask"

    // The agent's, as the helper told it last; "" while it is not known.
    property string state: ""
    property string account: ""
    property real toldAt: 0
    // It listed a tool in spite of every option, which --status cannot see: no more question goes to it until the shell starts again, whatever becomes of Search.
    readonly property bool unbounded: AskStopped.ids.indexOf(root.service.id) >= 0
    // The row of Search is there with it, and only with it.
    readonly property bool ready: root.enabled && root.state === "ready" && !root.unbounded
    readonly property bool looking: status.running

    // What --find told is not what --status tells.
    onEnabledChanged: {
        root.state = "";
        root.account = "";
        if (!root.enabled)
            root.turnedOff();
    }

    // What is being answered ends with it.
    signal turnedOff

    // Asks how the agent is; what was told lately is used again.
    function look(): void {
        if (root.tool === "") {
            root.state = "absent";
            return;
        }
        if (status.running || root.state !== "" && Services.fresh(root.state, root.toldAt, Date.now()))
            return;
        status.way = root.enabled ? "--status" : "--find";
        status.running = true;
    }

    // What Settings shows, after a look.
    function summary(): var {
        root.look();
        return {id: root.service.id, on: root.enabled, state: root.unbounded ? "old" : root.looking || root.state === "" ? "looking" : root.state, account: root.account};
    }

    // Sends `text`: on.piece(words) as they come, on.end(why) once. Returns {stop}.
    function ask(text: string, on: var): var {
        if (!root.enabled || root.tool === "" || root.unbounded) {
            on.end(root.unbounded ? "old" : "absent");
            return null;
        }
        const p = question.createObject(root, {
            command: [root.tool, root.service.id],
            text: text,
            on: on
        });
        p.running = true;
        // The answer ends at once; the helper is asked to end, and ends the agent's unit.
        return {
            stop: () => {
                if (p === null || p.on === null)
                    return;
                p.ended("stopped");
                p.running = false;
            }
        };
    }

    Process {
        id: status

        property string way: "--find"

        command: [root.tool, way, root.service.id]
        stdout: StdioCollector {
            id: said
        }
        onRunningChanged: {
            if (running)
                return;
            // The switch changed meanwhile: this answers another question.
            if ((status.way === "--status") !== root.enabled) {
                Qt.callLater(root.look);
                return;
            }
            const told = Services.status(said.text);
            root.toldAt = Date.now();
            if (told.state !== root.state)
                console.info("grassfield-shell: ask: " + root.service.id + ": " + told.state);
            root.state = told.state;
            root.account = told.account;
        }
    }

    Component {
        id: question

        Process {
            id: proc

            property string text: ""
            property var on: null

            readonly property Connections off: Connections {
                target: root

                function onTurnedOff(): void {
                    if (proc.on === null)
                        return;
                    proc.ended("stopped");
                    proc.running = false;
                }
            }

            function ended(why: string): void {
                const on = proc.on;
                proc.on = null;
                if (on === null)
                    return;
                if (Services.DOUBTS.indexOf(why) >= 0)
                    root.toldAt = 0;
                if (why === "unbounded")
                    AskStopped.add(root.service.id);
                on.end(why);
            }

            stdinEnabled: true
            stdout: SplitParser {
                onRead: data => {
                    const e = Services.event(data);
                    if (e?.end !== undefined)
                        proc.ended(e.end);
                    else if (e !== null && proc.on !== null)
                        proc.on.piece(e.piece);
                }
            }
            onStarted: {
                write(text);
                text = "";
                stdinEnabled = false; // the end of the text
            }
            onRunningChanged: {
                if (running)
                    return;
                Qt.callLater(() => {
                    // A helper that could not start, or was killed, said no end.
                    proc.ended("failed");
                    proc.destroy();
                });
            }
        }
    }
}
