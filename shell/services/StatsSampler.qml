pragma ComponentBehavior: Bound
pragma Singleton
import qs.lib
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import "StatsLogic.js" as Logic

// The shell's one reader of the computer's load (ADR-0106; docs/specs/menubar.md item 6, "System Stats"): the menu bar's item,
// its popover and the desktop's System widgets (SystemSampler, a view of it) all read here. With any user it reads /proc/stat,
// /proc/net/dev and /proc/meminfo every stats.sampleMs; while a bar shows the item or the popover is open (`charting`) it reads
// /proc/diskstats too and keeps stats.historySamples of each. Programs run only while the popover is open (`detailUsers`):
// `top` streams the busiest processes, `df` reads the disks' space every stats.processSeconds, and an NVIDIA card is read by one
// `nvidia-smi --loop` that streams a line per sample. Nothing runs with no user: a new user starts fresh deltas and empty graphs.
Singleton {
    id: root

    // Bars showing the item; open popovers; System widgets in view.
    property int users: 0
    property int detailUsers: 0
    property int widgetUsers: 0
    // Large System widgets on screen: the disks' space and the uptime, every stats.spaceSeconds.
    property int spaceUsers: 0
    readonly property bool measuresSpace: root.detailUsers > 0 || root.spaceUsers > 0

    readonly property bool charting: root.users > 0 || root.detailUsers > 0
    readonly property bool sampling: root.charting || root.widgetUsers > 0
    readonly property int historyMax: Tokens.statsHistorySamples

    // Whether a first delta came, so a figure means something.
    property bool haveSample: false
    // The processor: the last sample's shares, and their histories.
    property real cpu: 0
    property real cpuUser: 0
    property real cpuSystem: 0
    property var cpuUserHistory: []
    property var cpuSystemHistory: []
    // Memory in kB (StatsLogic.parseMemory) and the used share's history.
    property var memory: null
    readonly property real memoryShare: root.memory ? root.memory.used / root.memory.total : 0
    property var memoryHistory: []
    // Bytes per second over the last interval, and their histories.
    property real netIn: 0
    property real netOut: 0
    property var netInHistory: []
    property var netOutHistory: []
    property real diskRead: 0
    property real diskWrite: 0
    property var diskReadHistory: []
    property var diskWriteHistory: []
    // The graphics card (StatsLogic.parseGpu), null without an NVIDIA card or before its first line.
    property var gpu: null
    property var gpuHistory: []
    // Whether nvidia-smi gave up (no card, no driver, not installed): it is not started again while the shell runs.
    property bool gpuAbsent: false
    // The space of the machine's own disks (StatsLogic.parseDf).
    property var diskSpace: []
    // The busiest processes by `sortBy` (StatsLogic.parseTop, topBy), each with the card's share (`gpu`, null without a card
    // reading).
    readonly property var processes: Logic.topBy(Logic.withGpu(root.topProcesses, root.gpuByPid), root.sortBy, Tokens.statsProcessRows, !root.sortDescending)
    // The column the popover's process list is sorted by ("cpu", "gpu" or "memory") and its direction; kept while the shell runs.
    property string sortBy: "cpu"
    property bool sortDescending: true
    property var topProcesses: []
    // The card's share of each process (pid -> percent, StatsLogic.parsePmon), null until pmon's first line.
    property var gpuByPid: null
    // /proc/loadavg's three averages and the seconds since boot, read while the popover shows them.
    property var loadAverage: []
    property real uptimeSeconds: 0

    // The previous counters, each with when it was read (`at`, on a clock that never jumps).
    property var lastCpu: null
    property var lastNet: null
    property var lastDisks: null
    property int tick: 0
    readonly property ElapsedTimer clock: ElapsedTimer {}

    // A click on a column's header: sorts by it, highest first; again on the same column, reversed.
    function sortOn(key: string): void {
        root.sortDescending = root.sortBy === key ? !root.sortDescending : true;
        root.sortBy = key;
    }

    onSamplingChanged: {
        if (root.sampling)
            return;
        root.haveSample = false;
        root.tick = 0;
        root.lastCpu = null;
        root.lastNet = null;
        root.memory = null;
        root.cpu = 0;
        root.cpuUser = 0;
        root.cpuSystem = 0;
        root.netIn = 0;
        root.netOut = 0;
    }
    onChartingChanged: {
        if (root.charting)
            return;
        root.lastDisks = null;
        root.diskRead = 0;
        root.diskWrite = 0;
        root.cpuUserHistory = [];
        root.cpuSystemHistory = [];
        root.memoryHistory = [];
        root.netInHistory = [];
        root.netOutHistory = [];
        root.diskReadHistory = [];
        root.diskWriteHistory = [];
    }
    onDetailUsersChanged: {
        if (root.detailUsers > 0)
            return;
        root.gpu = null;
        root.gpuHistory = [];
        root.gpuByPid = null;
        root.topProcesses = [];
        root.loadAverage = [];
    }
    onMeasuresSpaceChanged: {
        if (root.measuresSpace)
            return;
        root.diskSpace = [];
        root.uptimeSeconds = 0;
    }

    function sample(): void {
        root.tick++;
        statFile.reload();
        netFile.reload();
        // Memory moves slowly: every fourth time is enough for a widget.
        if (root.charting || root.tick % 4 === 0)
            memFile.reload();
        if (root.charting)
            diskFile.reload();
        if (root.detailUsers > 0) {
            loadFile.reload();
            uptimeFile.reload();
        }
    }

    Timer {
        interval: Tokens.statsSampleMs
        running: root.sampling
        repeat: true
        onTriggered: root.sample()
    }

    // Each file is read once as its path comes (the first user), then with every sample.
    FileView {
        id: statFile
        path: root.sampling ? "/proc/stat" : ""
        printErrors: false
        onLoaded: {
            const now = Logic.parseCpu(statFile.text());
            if (now === null)
                return;
            if (root.lastCpu !== null) {
                const s = Logic.cpuShares(root.lastCpu, now);
                root.cpu = Logic.cpuLoad(root.lastCpu, now);
                root.cpuUser = s.user;
                root.cpuSystem = s.system;
                root.haveSample = true;
                if (root.charting) {
                    root.cpuUserHistory = Logic.push(root.cpuUserHistory, s.user, root.historyMax);
                    root.cpuSystemHistory = Logic.push(root.cpuSystemHistory, s.system, root.historyMax);
                }
            }
            root.lastCpu = now;
        }
    }

    FileView {
        id: memFile
        path: root.sampling ? "/proc/meminfo" : ""
        printErrors: false
        onLoaded: {
            const m = Logic.parseMemory(memFile.text());
            if (m === null)
                return;
            root.memory = m;
            if (root.charting)
                root.memoryHistory = Logic.push(root.memoryHistory, m.used / m.total, root.historyMax);
        }
    }

    FileView {
        id: netFile
        path: root.sampling ? "/proc/net/dev" : ""
        printErrors: false
        onLoaded: {
            const now = Logic.parseNetwork(netFile.text());
            if (now === null)
                return;
            now.at = root.clock.elapsedMs();
            if (root.lastNet !== null) {
                root.netIn = Logic.rate(root.lastNet.received, now.received, now.at - root.lastNet.at);
                root.netOut = Logic.rate(root.lastNet.sent, now.sent, now.at - root.lastNet.at);
                if (root.charting) {
                    root.netInHistory = Logic.push(root.netInHistory, root.netIn, root.historyMax);
                    root.netOutHistory = Logic.push(root.netOutHistory, root.netOut, root.historyMax);
                }
            }
            root.lastNet = now;
        }
    }

    FileView {
        id: diskFile
        path: root.charting ? "/proc/diskstats" : ""
        printErrors: false
        onLoaded: {
            const now = Logic.parseDisks(diskFile.text());
            if (now === null)
                return;
            now.at = root.clock.elapsedMs();
            if (root.lastDisks !== null) {
                root.diskRead = Logic.rate(root.lastDisks.read, now.read, now.at - root.lastDisks.at);
                root.diskWrite = Logic.rate(root.lastDisks.written, now.written, now.at - root.lastDisks.at);
                root.diskReadHistory = Logic.push(root.diskReadHistory, root.diskRead, root.historyMax);
                root.diskWriteHistory = Logic.push(root.diskWriteHistory, root.diskWrite, root.historyMax);
            }
            root.lastDisks = now;
        }
    }

    FileView {
        id: loadFile
        path: root.detailUsers > 0 ? "/proc/loadavg" : ""
        printErrors: false
        onLoaded: {
            const f = loadFile.text().trim().split(/\s+/).slice(0, 3).map(Number);
            if (f.length === 3 && f.every(n => isFinite(n)))
                root.loadAverage = f;
        }
    }

    FileView {
        id: uptimeFile
        path: root.measuresSpace ? "/proc/uptime" : ""
        printErrors: false
        onLoaded: {
            const s = Number(uptimeFile.text().trim().split(/\s+/)[0]);
            if (isFinite(s))
                root.uptimeSeconds = s;
        }
    }

    // NVIDIA's card, while the popover is open: one line per sample from a process that stays (a call per sample would start
    // the driver's client each time). It ends by itself before any line without a card, a driver or the program: not tried again.
    // One that ends after it gave lines is started again (KeptProcess; stability audit of 2026-12-30, ST-C06), as are the two below.
    KeptProcess {
        id: gpuReader
        name: "the graphics card reader (nvidia-smi)"
        property bool gotLine: false
        command: ["nvidia-smi", "--query-gpu=utilization.gpu,memory.used,memory.total,temperature.gpu,power.draw,name",
            "--format=csv,noheader,nounits", "--loop-ms=" + Tokens.statsSampleMs]
        wanted: root.detailUsers > 0 && !root.gpuAbsent
        stdout: SplitParser {
            onRead: data => {
                // The first card only: a second card's line, in the same sample, would make the graph jump between them.
                const g = Logic.parseGpu(data);
                if (g === null || root.detailUsers <= 0)
                    return;
                gpuReader.gotLine = true;
                if (root.gpu !== null && root.gpu.name !== g.name)
                    return;
                root.gpu = g;
                root.gpuHistory = Logic.push(root.gpuHistory, g.load, root.historyMax);
            }
        }
        onRunningChanged: {
            if (gpuReader.running)
                gpuReader.gotLine = false;
            else if (root.detailUsers > 0 && !gpuReader.gotLine)
                root.gpuAbsent = true;
        }
    }

    // The card's share of each process, from one `nvidia-smi pmon` over the same interval as top, once a card was read.
    KeptProcess {
        id: pmonReader
        name: "the graphics card's process reader (nvidia-smi pmon)"
        command: ["nvidia-smi", "pmon", "-s", "u", "-d", String(Tokens.statsProcessSeconds)]
        wanted: root.detailUsers > 0 && root.gpu !== null
        stdout: SplitParser {
            onRead: data => {
                const p = Logic.parsePmon(data);
                if (p === null || root.detailUsers <= 0)
                    return;
                const next = Object.assign({}, root.gpuByPid || {});
                next[p.pid] = p.load;
                root.gpuByPid = next;
            }
        }
    }

    // The processes, measured by top over stats.processSeconds; every row is kept, so the list can be sorted by any column
    // (topBy). top's first frame counts since each process started: it is skipped. Rows are kept from a frame's column header
    // to the next frame.
    KeptProcess {
        id: topReader
        name: "the process reader (top)"
        property var rows: []
        property bool inRows: false
        property int frames: 0
        command: ["env", "LC_ALL=C", "top", "-b", "-w", "512", "-o", "%CPU", "-d", String(Tokens.statsProcessSeconds)]
        wanted: root.detailUsers > 0
        stdout: SplitParser {
            onRead: data => {
                // A frame's blank line comes glued to the front of the next line: headers are matched after any leading space.
                if (/^\s*top - /.test(data)) {
                    if (topReader.frames > 1 && root.detailUsers > 0)
                        root.topProcesses = Logic.parseTop(topReader.rows, topReader.rows.length);
                    topReader.frames++;
                    topReader.rows = [];
                    topReader.inRows = false;
                } else if (/^\s*PID\s/.test(data)) {
                    topReader.inRows = true;
                } else if (topReader.inRows) {
                    topReader.rows.push(data);
                }
            }
        }
        onRunningChanged: {
            if (!topReader.running) {
                topReader.frames = 0;
                topReader.rows = [];
                topReader.inRows = false;
            }
        }
    }

    // The disks' space: one `df` when the popover opens, then every stats.processSeconds while it stays open; every stats.spaceSeconds
    // for the widgets alone, with the uptime.
    Timer {
        interval: (root.detailUsers > 0 ? Tokens.statsProcessSeconds : Tokens.statsSpaceSeconds) * 1000
        repeat: true
        triggeredOnStart: true
        running: root.measuresSpace
        onTriggered: {
            dfReader.running = true;
            uptimeFile.reload();
        }
    }

    Process {
        id: dfReader
        property var rows: []
        command: ["env", "LC_ALL=C", "df", "-B1", "-P", "-l"]
        stdout: SplitParser {
            onRead: data => dfReader.rows.push(data)
        }
        // Quickshell's qmltypes name QProcess::ExitStatus without exporting it (metadata quirk).
        // qmllint disable signal-handler-parameters
        onExited: exitCode => {
            // qmllint enable signal-handler-parameters
            if (root.measuresSpace)
                root.diskSpace = Logic.parseDf(dfReader.rows);
            dfReader.rows = [];
        }
    }
}
