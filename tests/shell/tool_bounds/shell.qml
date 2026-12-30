pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import "services/AgentUsageLogic.js" as AgentUsage
import "services/AppEnergyLogic.js" as AppEnergy
import "platform/ConfigErrors.js" as ConfigErrors

// Stability audit ST-C07 and ST-C13: the tools the shell waits for are stopped after a time, and what it takes from them is
// capped where it comes in. The commands are the ones the services build (AgentUsageLogic.updateCommand,
// ConfigErrors.bounded, AppEnergyLogic.bounded), run here on stand-ins: one that never ends, one that writes megabytes.
// Each must end by itself, leave no process behind and hand over no more than its cap. Offscreen
// (scripts/dev/test.sh: `qs -p tests/shell/tool_bounds`). Prints "tool-bounds: PASS" or the failures.
ShellRoot {
    id: root

    readonly property string dir: (Quickshell.env("GRASSFIELD_TEST_TMP") || "/tmp") + "/gf-tool-bounds-" + Date.now() + "-" + Math.floor(Math.random() * 1e6)
    // The stand-ins: `hang` never ends by itself and leaves a mark when it is stopped; `loud` writes 3 MB on its error output, a
    // last line after them, and one line on its output; `big` answers with 1 MB of valid JSON.
    readonly property string setup: 'mkdir -p "$1" && cd "$1" && '
        + 'printf \'#!/bin/sh\\ntrap "echo stopped >>%s/marks; exit 0" TERM\\necho "$$" >>%s/pids\\nsleep 300 &\\nwait\\n\' "$1" "$1" >hang && '
        + 'printf \'#!/bin/sh\\nhead -c 3000000 /dev/zero | tr "\\\\0" x >&2\\necho >&2\\necho "the last line: $*" >&2\\necho out\\n\' >loud && '
        + 'printf \'#!/bin/sh\\nprintf "[\\\\""; head -c 1000000 /dev/zero | tr "\\\\0" e; printf "\\\\"]"\\n\' >big && '
        + 'printf \'#!/bin/sh\\necho "[\\\\"one error\\\\"]"\\n\' >small && chmod +x hang loud big small'

    property var failures: []
    function check(name: string, ok: bool, seen: string): void {
        if (!ok) {
            failures.push(name);
            console.log("  not so: " + name + " (" + seen + ")");
        }
    }

    // Each: the command, the longest it may take (ms), and what its end must look like.
    readonly property var cases: [{
            name: "the agent usage update that never ends is stopped",
            argv: () => AgentUsage.updateCommand(root.dir + "/hang", "normal", [], [], 1),
            within: 5000,
            then: r => root.check("stopped, and said so by its exit status", AgentUsage.updateCut(r.code) && !AgentUsage.updateCut(0) && !AgentUsage.updateCut(1), "exit " + r.code)
        }, {
            name: "the agent usage update's error output: its end only",
            argv: () => AgentUsage.updateCommand(root.dir + "/loud", "limits", ["agy"], ["claude"]),
            within: 20000,
            then: r => {
                root.check("at most " + AgentUsage.updateLogBytes + " bytes of 3 MB", r.err.length > 0 && r.err.length <= AgentUsage.updateLogBytes, r.err.length + " chars");
                root.check("the end of it, with the updater's arguments", r.err.endsWith("the last line: --limits-only --except claude agy\n"), JSON.stringify(r.err.slice(-80)));
                root.check("its output is passed on, and it ends by itself", r.out === "out\n" && r.code === 0, JSON.stringify(r.out.slice(0, 40)) + " exit " + r.code);
            }
        }, {
            name: "the config errors query that never ends is stopped",
            argv: () => ConfigErrors.bounded([root.dir + "/hang"], 1),
            within: 5000,
            then: r => root.check("no answer: nothing changes", ConfigErrors.parse(r.out) === null && ConfigErrors.action(ConfigErrors.parse(r.out), "shown") === "keep", JSON.stringify(r.out.slice(0, 40)))
        }, {
            name: "the config errors answer is capped",
            argv: () => ConfigErrors.bounded([root.dir + "/big"]),
            within: 20000,
            then: r => {
                root.check("at most " + ConfigErrors.maxAnswerBytes + " bytes of 1 MB", r.out.length === ConfigErrors.maxAnswerBytes, r.out.length + " chars");
                root.check("a cut answer is no answer", ConfigErrors.parse(r.out) === null, "");
            }
        }, {
            name: "a config errors answer of an ordinary size is read as before",
            argv: () => ConfigErrors.bounded([root.dir + "/small"]),
            within: 20000,
            then: r => root.check("its errors", JSON.stringify(ConfigErrors.parse(r.out)) === "[\"one error\"]", JSON.stringify(r.out.slice(0, 40)))
        }, {
            name: "the energy helper that never ends is stopped",
            argv: () => AppEnergy.bounded(AppEnergy.resetArgs([root.dir + "/hang"]), 1),
            within: 5000,
            then: r => root.check("an empty answer asks again later", AppEnergy.nextRunMs(r.out) === AppEnergy.maxTickMs, JSON.stringify(r.out.slice(0, 40)))
        }]

    property int index: -1
    property real startedAt: 0
    property var result: ({})
    property int ended: 0

    function next(): void {
        root.index++;
        if (root.index >= root.cases.length) {
            leftovers.running = true;
            return;
        }
        root.result = {out: "", err: "", code: -1};
        root.ended = 0;
        root.startedAt = Date.now();
        tool.command = root.cases[root.index].argv();
        limit.interval = root.cases[root.index].within;
        limit.restart();
        tool.running = true;
    }

    // The exit and the end of both streams, in whatever order they come.
    function part(): void {
        if (++root.ended < 3)
            return;
        limit.stop();
        const c = root.cases[root.index];
        const ms = Date.now() - root.startedAt;
        root.check(c.name + ": ended by itself", true, "");
        console.log("tool-bounds: " + c.name + ": " + ms + " ms");
        c.then(root.result);
        root.next();
    }

    Process {
        id: tool
        stdout: StdioCollector {
            onStreamFinished: {
                root.result.out = text;
                root.part();
            }
        }
        stderr: StdioCollector {
            onStreamFinished: {
                root.result.err = text;
                root.part();
            }
        }
        // qmllint disable signal-handler-parameters
        onExited: exitCode => {
            root.result.code = exitCode;
            root.part();
        }
        // qmllint enable signal-handler-parameters
    }

    Timer {
        id: limit
        onTriggered: {
            root.check(root.cases[root.index].name + ": ended by itself", false, "still running after " + interval + " ms");
            root.finish();
        }
    }

    // Every stand-in that never ends was stopped (its mark), and none of them is left (its process is gone, or ended and not
    // collected yet by whoever inherited it).
    Process {
        id: leftovers
        command: ["sh", "-c", "sleep 0.3; started=$(wc -l <\"$1/pids\"); stopped=$(wc -l <\"$1/marks\" 2>/dev/null || echo 0); alive=0; for p in $(cat \"$1/pids\"); do st=$(cut -d' ' -f3 <\"/proc/$p/stat\" 2>/dev/null) && [ \"$st\" != Z ] && alive=$((alive + 1)); done; echo \"$started $stopped $alive\"", "sh", root.dir]
        stdout: StdioCollector {
            onStreamFinished: {
                root.check("the three that never end were stopped, none is left", text.trim() === "3 3 0", "started, stopped, alive: " + text.trim());
                root.finish();
            }
        }
    }

    function finish(): void {
        console.log("tool-bounds: " + (root.failures.length === 0 ? "PASS (" + root.cases.length + " commands)" : "FAIL " + root.failures.join("; ")));
        cleanup.running = true;
    }

    Process {
        id: cleanup
        command: ["sh", "-c", "for p in $(cat \"$1/pids\" 2>/dev/null); do kill \"$p\" 2>/dev/null; done; rm -rf -- \"$1\"", "sh", root.dir]
        onRunningChanged: {
            if (!running && root.index >= 0)
                Qt.exit(root.failures.length === 0 ? 0 : 1);
        }
    }

    Process {
        id: prepare
        command: ["sh", "-c", root.setup, "sh", root.dir]
        running: true
        // qmllint disable signal-handler-parameters
        onExited: exitCode => {
            if (exitCode !== 0) {
                root.index = 0;
                root.check("the stand-ins could be written", false, "exit " + exitCode);
                root.finish();
            } else {
                root.next();
            }
        }
        // qmllint enable signal-handler-parameters
    }
}
