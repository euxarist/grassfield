pragma Singleton
pragma ComponentBehavior: Bound
import qs.lib
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import "AgentUsageLogic.js" as Logic

// Agent usage (docs/specs/menubar.md, "Agent Usage"): reads the records Omarchy's agent-usage collectors write into
// $XDG_STATE_HOME/omarchy/agents/usage, watches them, and keeps them refreshed with Omarchy's own omarchy-agent-usage-update.
// While the item is off no file is read or watched and no program runs; the updater, which asks each service for its limits, never
// starts while the session is locked or on a computer with no agent (ADR-0106).
// The panel and the menu bar item are displays (AgentUsagePopover.qml, MenuBar.qml); the decisions are AgentUsageLogic.js's,
// unit-tested (tests/unit/tst_agentusagelogic.qml). A dev session reads the records but never runs the updater against the
// owner's machine (ADR-0019).
Singleton {
    id: root

    readonly property string home: Quickshell.env("HOME") || ""
    readonly property string omarchyDir: Logic.omarchyPath(Quickshell.env("OMARCHY_PATH"))
    // A dev session reads its own scratch folder (GRASSFIELD_AGENT_USAGE_DIR, else under Mode.stateDir), never the owner's data.
    readonly property string agentsDir: Mode.dev
        ? (Mode.devValue("AGENT_USAGE_DIR") || Mode.stateDir + "/omarchy/agents")
        : Logic.agentsDir({HOME: root.home, XDG_STATE_HOME: Quickshell.env("XDG_STATE_HOME")})
    readonly property string usageDir: root.agentsDir + "/usage"
    readonly property string orderPath: root.agentsDir + "/order.json"
    readonly property string updateProgram: root.omarchyDir + "/bin/omarchy-agent-usage-update"
    readonly property bool enabled: Settings.menubarShowAgentUsage
    // An agent's command was found (looked for once, when there is no record at all).
    property bool agentFound: false
    readonly property bool canUpdate: root.enabled && root.switchesRead && !Mode.dev && !SessionState.locked && (root.agentIds.length > 0 || root.agentFound)
    // The updater ran since the item was turned on: with still nothing to show, it is not run again.
    property bool triedOnce: false

    readonly property string omarchyConfigPath: (Mode.dev ? Mode.configDir : (Quickshell.env("XDG_CONFIG_HOME") || root.home + "/.config")) + "/omarchy/shell.json"

    // The ids the last directory listing found, and the records by id (raw objects from the files).
    property var agentIds: []
    property var recordMap: ({})
    // The records' updatedAt timestamps, apart from the content so an update that only bumps them does not rebuild the display.
    property var updatedAtMap: ({})
    property int dataRevision: 0
    // Omarchy's agents plugin switches off agents in shell.json: their ids are skipped and passed as --except.
    property var disabledIds: []
    // Those switches were read, or there is no such file: until then no agent's service is asked (one switched off could be).
    property bool switchesRead: false
    // Omarchy's drag order (order.json), ids of rows.
    property var order: []
    // An updater run is going on.
    readonly property bool busy: updateProcess.running
    // The records as normalized providers with data, and the rows the popover lists.
    readonly property var providers: {
        const list = [];
        for (const id in root.recordMap) {
            const p = Logic.normalize(root.recordMap[id]);
            if (p && Logic.hasData(p) && Logic.providerEnabled(p.providerId, root.disabledIds))
                list.push(p);
        }
        list.sort((a, b) => a.providerName.localeCompare(b.providerName) || a.providerId.localeCompare(b.providerId));
        return list;
    }
    readonly property var lines: Logic.visibleLines(root.providers, root.order)
    readonly property var summary: Logic.summary(root.providers)
    readonly property bool hasData: root.providers.length > 0
    readonly property double updatedAtMs: {
        let max = 0;
        for (const id in root.updatedAtMap) {
            const ms = Number(root.updatedAtMap[id]) || 0;
            if (ms > max)
                max = ms;
        }
        return max;
    }
    readonly property var retryIds: Logic.retryAgentIds(Object.values(root.recordMap), root.disabledIds)
    // A line new sessions use is nearly out (Logic.alarming): the menu bar's glyph says so with its exclamation. Checked
    // again with each record change; the updater runs at least every refresh interval.
    readonly property bool alarming: Logic.alarming(root.lines, Date.now())
    readonly property string binDir: root.omarchyDir + "/bin"
    // Opening an agent starts a terminal on the owner's desktop: never from a dev session (ADR-0019).
    readonly property bool canLaunch: !Mode.dev

    // Opens a line's coding agent (Logic.launchArgv); nothing for a line without one.
    function launchLine(line: var): bool {
        const argv = Logic.launchArgv(line, root.binDir);
        if (argv.length === 0)
            return false;
        root.start(argv);
        return true;
    }

    // The default agent, or Omarchy's chooser when none is set (omarchy-agent --pick): the menu bar item's right click.
    function launchPicker(): void {
        root.start([root.binDir + "/omarchy-agent", "--pick"]);
    }

    function start(argv: var): void {
        if (!root.canLaunch) {
            console.info("agent-usage: a dev session does not start", JSON.stringify(argv));
            return;
        }
        Apps.whenScopeKnown(() => Quickshell.execDetached(Apps.scoped(argv)));
    }

    readonly property bool nearLimit: Logic.nearLimit(root.providers)

    function rescanAgents(): void {
        if (!root.enabled)
            return;
        if (listProcess.running) {
            root.rescanPending = true;
            return;
        }
        root.rescanPending = false;
        listProcess.running = true;
    }

    property bool rescanPending: false

    function applyAgentListing(output: string): void {
        if (!root.enabled)
            return;
        const ids = Logic.fileIds(output);
        if (ids.length === 0 && !Mode.dev && !root.agentFound && !agentProbe.running)
            agentProbe.running = true;
        if (JSON.stringify(ids) === JSON.stringify(root.agentIds))
            return;
        root.agentIds = ids;
    }

    function reloadRecords(): void {
        for (let i = 0; i < recordInstantiator.count; i++) {
            const item = recordInstantiator.objectAt(i) as AgentUsageRecord;
            if (item)
                item.reload();
        }
    }

    function applyRecord(id: string, text: string): void {
        const next = Object.assign({}, root.recordMap);
        const nextUpdated = Object.assign({}, root.updatedAtMap);
        if (text === "") {
            if (next[id] === undefined)
                return;
            delete next[id];
            delete nextUpdated[id];
        } else {
            const record = Logic.parseRecord(text);
            if (!record) {
                if (next[id] === undefined)
                    return;
                delete next[id];
                delete nextUpdated[id];
            } else {
                next[id] = record;
                nextUpdated[id] = Logic.parseTime(record.updatedAt);
            }
        }
        root.recordMap = next;
        root.updatedAtMap = nextUpdated;
        root.dataRevision += 1;
        root.scheduleRetry();
    }

    // Only the timestamp changed (every updater run stamps updatedAt): keep the display as it is.
    function touchRecord(id: string, stamp: string): void {
        if (root.recordMap[id] === undefined)
            return;
        const next = Object.assign({}, root.updatedAtMap);
        next[id] = Logic.parseTime(stamp);
        root.updatedAtMap = next;
    }

    function removeRecord(id: string): void {
        if (root.recordMap[id] === undefined && root.updatedAtMap[id] === undefined)
            return;
        const next = Object.assign({}, root.recordMap);
        delete next[id];
        const nextUpdated = Object.assign({}, root.updatedAtMap);
        delete nextUpdated[id];
        root.recordMap = next;
        root.updatedAtMap = nextUpdated;
        root.dataRevision += 1;
        root.scheduleRetry();
    }

    function pruneRecord(id: string): void {
        if (root.agentIds.indexOf(id) < 0)
            root.removeRecord(id);
    }

    Component.onCompleted: {
        if (root.enabled)
            root.rescanAgents();
    }

    onEnabledChanged: {
        if (root.enabled) {
            root.rescanAgents();
            return;
        }
        root.agentIds = [];
        root.agentFound = false;
        root.switchesRead = false;
        root.triedOnce = false;
        root.pendingKind = "";
        root.pendingIds = [];
        retryTimer.stop();
    }

    // Each name in full: a name built at run time cannot be checked (tests/ci/run_mode.py).
    readonly property var updateEnvironment: {
        const path = Quickshell.env("PATH") || "";
        const all = {
            OMARCHY_PATH: root.omarchyDir,
            PATH: root.omarchyDir + "/bin" + (path !== "" ? ":" + path : ""),
            HOME: Quickshell.env("HOME"),
            USER: Quickshell.env("USER"),
            LOGNAME: Quickshell.env("LOGNAME"),
            LANG: Quickshell.env("LANG"),
            LC_ALL: Quickshell.env("LC_ALL"),
            XDG_STATE_HOME: Quickshell.env("XDG_STATE_HOME"),
            XDG_CONFIG_HOME: Quickshell.env("XDG_CONFIG_HOME"),
            XDG_CACHE_HOME: Quickshell.env("XDG_CACHE_HOME"),
            XDG_DATA_HOME: Quickshell.env("XDG_DATA_HOME"),
            XDG_RUNTIME_DIR: Quickshell.env("XDG_RUNTIME_DIR")
        };
        const env = {};
        for (const name in all) {
            if (all[name])
                env[name] = all[name];
        }
        return env;
    }

    Process {
        id: listProcess
        running: false
        command: ["find", root.usageDir, "-maxdepth", "1", "-name", "*.json", "-printf", "%f\n"]

        stdout: StdioCollector {
            waitForEnd: true
            onStreamFinished: root.applyAgentListing(text)
        }

        // Quickshell's qmltypes name QProcess::ExitStatus without exporting it (metadata quirk).
        // qmllint disable signal-handler-parameters
        onExited: {
            if (root.rescanPending) {
                root.rescanPending = false;
                root.rescanAgents();
            }
        }
        // qmllint enable signal-handler-parameters
    }

    // No record yet: is there an agent on this computer at all? One look at the agents' commands (a tool installed for one person is
    // often in ~/.local/bin, outside the session's PATH). It exits 0 when it finds one.
    Process {
        id: agentProbe
        running: false
        command: ["sh", "-c", 'PATH="$PATH:$HOME/.local/bin:$HOME/.local/share/mise/shims"; for a; do command -v "$a" >/dev/null 2>&1 && exit 0; done; exit 1', "sh"].concat(Logic.agentCommands())

        // Quickshell's qmltypes name QProcess::ExitStatus without exporting it (metadata quirk).
        // qmllint disable signal-handler-parameters
        onExited: exitCode => root.agentFound = root.enabled && exitCode === 0
        // qmllint enable signal-handler-parameters
    }

    Instantiator {
        id: recordInstantiator
        model: root.agentIds

        delegate: AgentUsageRecord {
            required property var modelData
            agentId: String(modelData)
            path: root.usageDir + "/" + agentId + ".json"
            onParsed: (id, text) => root.applyRecord(id, text)
            onTouched: (id, stamp) => root.touchRecord(id, stamp)
        }

        onObjectRemoved: (index, object) => {
            const item = object as AgentUsageRecord;
            if (item)
                Qt.callLater(() => root.pruneRecord(item.agentId));
        }
    }

    FileView {
        id: omarchySettingsFile
        path: root.enabled ? root.omarchyConfigPath : ""
        watchChanges: true
        printErrors: false
        onFileChanged: omarchySettingsFile.reload()
        // A file that cannot be read leaves the last switches in place.
        onLoaded: {
            const ids = Logic.disabledProviders(omarchySettingsFile.text());
            if (ids === null)
                return;
            root.disabledIds = ids;
            root.switchesRead = true;
        }
        onLoadFailed: error => {
            if (!root.enabled || error !== FileViewError.FileNotFound)
                return;
            root.disabledIds = [];
            root.switchesRead = true;
        }
    }

    FileView {
        id: orderFile
        path: root.enabled ? root.orderPath : ""
        watchChanges: true
        atomicWrites: true
        printErrors: false
        onFileChanged: orderFile.reload()
        onLoaded: {
            let parsed = [];
            try {
                parsed = JSON.parse(orderFile.text());
            } catch (e) {
                parsed = [];
            }
            root.order = Array.isArray(parsed) ? parsed.map(String) : [];
        }
        onLoadFailed: root.order = []
    }

    // The updater (omarchy-agent-usage-update): full every refresh interval while the item is on (canUpdate), limits again when the
    // panel opens and the records are old, and a single 30-second retry for an agent whose record advises it. Bounded in time,
    // and only the end of its error output is taken (Logic.updateCommand).
    Process {
        id: updateProcess
        running: false
        environment: root.updateEnvironment

        // Quickshell's qmltypes name QProcess::ExitStatus without exporting it (metadata quirk).
        // qmllint disable signal-handler-parameters
        onExited: exitCode => {
            if (Logic.updateCut(exitCode))
                console.warn("agent-usage: the update did not end in " + Logic.updateLimitSec + " s and was stopped");
            root.finishUpdate();
        }
        // qmllint enable signal-handler-parameters
        stderr: StdioCollector {
            waitForEnd: true
            onStreamFinished: if (text.trim() !== "") console.warn("agent-usage", text.trim())
        }
    }

    property string pendingKind: ""
    property var pendingIds: []

    function runUpdate(kind: string, ids: var): void {
        if (!root.canUpdate)
            return;
        if (updateProcess.running) {
            if (kind === "force" || root.pendingKind === "") {
                root.pendingKind = kind;
                root.pendingIds = ids ? ids.slice() : [];
            }
            return;
        }
        // The agents' programs and the MCP servers they start are third-party processes: inside the shell's unit their memory
        // counts against grassfield-shell.service's MemoryHigh and can hold the whole shell back, so the updater and all it
        // starts run in a transient scope of their own (Apps.helperScoped).
        updateProcess.command = Apps.helperScoped(Logic.updateCommand(root.updateProgram, kind, ids || [], root.disabledIds), "Grassfield Agent Usage update");
        updateProcess.running = true;
    }

    function finishUpdate(): void {
        root.rescanAgents();
        root.reloadRecords();
        Qt.callLater(() => {
            root.scheduleRetry();
        });
        if (root.pendingKind !== "") {
            const kind = root.pendingKind;
            const ids = root.pendingIds;
            root.pendingKind = "";
            root.pendingIds = [];
            root.runUpdate(kind, ids);
        }
    }

    function refresh(force: bool): void {
        root.runUpdate(force === true ? "force" : "normal", []);
    }

    // Called when the popover opens: its numbers should not be older than openRefreshAfterSec.
    function opened(): void {
        if (Logic.stale(root.updatedAtMs, Date.now(), Tokens.agentUsageOpenRefreshAfterSec * 1000))
            root.runUpdate("limits", []);
        root.rescanAgents();
    }

    readonly property int refreshSeconds: root.nearLimit ? Math.min(Tokens.agentUsageOpenRefreshAfterSec, Tokens.agentUsageRefreshIntervalSec) : Tokens.agentUsageRefreshIntervalSec

    // It starts with the item and after each unlock; records known to be fresh are left as they are.
    Timer {
        id: refreshTimer
        interval: root.refreshSeconds * 1000
        running: root.canUpdate && (root.hasData || !root.triedOnce)
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            root.triedOnce = true;
            if (!root.hasData || Logic.stale(root.updatedAtMs, Date.now(), refreshTimer.interval / 2))
                root.refresh(false);
        }
    }

    Timer {
        id: retryTimer
        interval: Tokens.agentUsageRetryAfterSec * 1000
        repeat: false
        onTriggered: root.runUpdate("limits", root.retryIds)
    }

    function scheduleRetry(): void {
        if (root.retryIds.length > 0 && root.canUpdate)
            retryTimer.restart();
        else
            retryTimer.stop();
    }
}
