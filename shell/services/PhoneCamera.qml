pragma Singleton
pragma ComponentBehavior: Bound
import qs.platform
import qs.lib
import qs.services
import QtCore as Core
import QtQuick
import Quickshell
import Quickshell.Io
import "PhoneCameraLogic.js" as Logic

// The phone as this computer's camera, or its scanner (docs/specs/phone-camera.md; ADR-0119; cahier des charges R-6.24): the program
// grassfield-phone-camera, which runs from the person's request to its end and no longer, and what it says (PhoneCameraLogic.js). The panel is
// PhoneCameraPanel.qml; while the program runs without it, In Progress shows it with Stop. Nothing starts while the session is locked, and the
// lock ends what runs.
Singleton {
    id: root

    // The documents of a phone are in Downloads: `paths`. And the camera that the apps were using went away by itself.
    signal written(paths: var)
    signal lost(why: string)

    readonly property string kind: "phoneCamera"
    // Dev: the program built by apps/phone-camera/build-direct.sh (GRASSFIELD_PHONE_CAMERA names another, for tests); the session: the
    // package's, by its whole path.
    readonly property string tool: Mode.dev ? (Mode.devValue("PHONE_CAMERA") || Quickshell.shellPath("../.dev/build/grassfield-phone-camera")) : "/usr/lib/grassfield/grassfield-phone-camera"

    property var state: Logic.off()
    readonly property bool running: program.running
    readonly property bool on: ["starting", "waiting", "joined"].indexOf(root.state.phase) >= 0
    readonly property var code: root.state.codes[root.state.at] ?? null
    readonly property bool shown: Popups.kind === root.kind
    // The line that adds the camera every app sees, where there is none: this shell's own words, for the kernel that runs.
    readonly property string setup: root.state.phase === "waiting" && root.state.camera === "" ? Logic.setup(kernel.text().trim()) : ""
    // The devices of Connect the page can be opened on, and the last one it went to.
    readonly property var takers: Logic.takers(Connect.devices)
    property string sentTo: ""
    property bool sendFailed: false

    // For `use` ("camera", "documents"), in its panel. A phone that is there already goes on.
    function open(use: string): void {
        if (SessionState.refuses("phone camera"))
            return;
        if (!root.on)
            root.start(use);
        Popups.openCentered(root.kind, {}, "");
    }

    function start(use: string): void {
        if (SessionState.locked)
            return;
        // The program is given the folder of the documents, and says their names alone.
        root.state = Logic.begun(use, decodeURIComponent(String(Core.StandardPaths.writableLocation(Core.StandardPaths.DownloadLocation)).replace(/^file:\/\//, "")));
        root.sentTo = "";
        root.sendFailed = false;
        // The one that ends leaves its port first (onRunningChanged).
        if (program.running)
            program.end();
        else
            wall.look();
    }

    function again(): void {
        root.start(root.state.use);
    }

    function stop(): void {
        root.state = Logic.off();
        program.end();
    }

    // The panel closed: a code that nobody was given is for nobody any more.
    onShownChanged: {
        if (!root.shown && root.state.phase !== "joined" && !(root.state.phase === "waiting" && root.sentTo !== ""))
            root.stop();
    }

    function another(): void {
        root.state = Object.assign({}, root.state, {at: (root.state.at + 1) % Math.max(1, root.state.codes.length)});
    }

    // The page in the browser of a paired phone, instead of the code (the way of ContinuePage.qml).
    function send(device: var): void {
        if (root.state.phase !== "waiting" || root.code === null)
            return;
        root.sentTo = device.id;
        root.sendFailed = false;
        Connect.sendPage(device.id, root.code.address, error => {
            if (error !== "" && root.sentTo === device.id) {
                root.sentTo = "";
                root.sendFailed = true;
            }
        });
    }

    readonly property bool locked: SessionState.locked
    onLockedChanged: {
        if (root.locked && root.state.phase !== "")
            root.stop();
    }

    // The documents of the phone, in Files.
    function reveal(paths: var): void {
        Apps.openDetached(["grassfield-files", "--select", "--", paths[0]]);
    }

    // One of them, with the app for it: the file itself, never what a link by its name leads to.
    function openDocument(path: string): void {
        looked.path = path;
        looked.running = true;
    }

    Process {
        id: looked

        property string path: ""

        command: ["sh", "-c", "[ -f \"$1\" ] && [ ! -L \"$1\" ]", "sh", looked.path]
        // Quickshell's qmltypes name QProcess::ExitStatus without exporting it (metadata quirk).
        // qmllint disable signal-handler-parameters
        onExited: exitCode => {
            // qmllint enable signal-handler-parameters
            if (exitCode === 0)
                Apps.openDetached(["xdg-open", looked.path]);
        }
    }

    // ---- the firewall, before anything listens ----

    // It is Omarchy's, and closed; Connect opens the ports this program uses (grassfield-connect-helper). A dev process listens to this computer
    // alone, whatever the firewall says.
    Process {
        id: wall

        property string answer: ""

        function look(): void {
            if (Mode.dev && Mode.devValue("PHONE_CAMERA_WALL") === "") {
                root.launch("open");
                return;
            }
            wall.answer = "";
            ufw.reload();
            wall.running = true;
        }

        command: Mode.dev ? ["echo", Mode.devValue("PHONE_CAMERA_WALL")] : ["/usr/lib/grassfield/grassfield-connect-set"]
        stdout: StdioCollector {
            onStreamFinished: wall.answer = text
        }
        onExited: root.launch(Logic.firewall(wall.answer, ufw.text()))
    }

    FileView {
        id: ufw
        path: Mode.dev ? "" : "/etc/ufw/ufw.conf"
        blockLoading: true
        printErrors: false
    }

    // The package of the kernel that runs, looked at when the panel has something to say about it.
    FileView {
        id: release
        path: root.state.phase === "waiting" && root.state.camera === "" ? "/proc/sys/kernel/osrelease" : ""
        blockLoading: true
        printErrors: false
    }
    FileView {
        id: kernel
        path: release.path !== "" && /^[\w.+-]+$/.test(release.text().trim()) ? "/usr/lib/modules/" + release.text().trim() + "/pkgbase" : ""
        blockLoading: true
        printErrors: false
    }

    property string wallSays: ""
    function launch(says: string): void {
        if (root.state.phase !== "starting")
            return;
        root.wallSays = says;
        if (says === "closed")
            root.state = Object.assign({}, root.state, {phase: "closed"});
        else
            program.running = true;
    }

    // ---- the program ----

    Process {
        id: program

        // It ends when its input does.
        function end(): void {
            if (!program.running)
                return;
            program.stdinEnabled = false;
            late.restart();
        }

        command: [root.tool, root.state.use === "documents" ? "documents" : "camera", qsTr("Scan", "the beginning of a file’s name"), root.state.folder]
        stdinEnabled: true
        stdout: SplitParser {
            onRead: line => root.heard(line)
        }
        onRunningChanged: {
            if (program.running)
                return;
            late.stop();
            program.stdinEnabled = true;
            if (root.state.phase === "starting")
                wall.look();
            else if (root.on)
                root.heard("{\"state\":\"ended\",\"why\":\"broken\"}");
        }
    }

    Timer {
        id: late
        interval: 2000
        onTriggered: program.signal(9)
    }

    function heard(line: string): void {
        // What a program that is being ended still says is of the time before.
        if (!program.stdinEnabled)
            return;
        const before = root.state;
        root.state = Logic.after(before, line);
        // It said its last word: it goes now, or it is made to.
        if (root.state.phase === "ended")
            program.end();
        if (root.state.files !== before.files && root.state.files.length > 0)
            root.written(root.state.files);
        if (!root.shown && Logic.lost(before, root.state))
            root.lost(root.state.why);
    }

    // ---- In Progress ----

    readonly property string entryTitle: {
        if (!root.on || (root.shown && root.state.phase !== "joined"))
            return "";
        if (root.state.phase !== "joined")
            return qsTr("Waiting for the phone");
        return root.state.live === "live" || root.state.live === "paused" ? qsTr("The phone’s camera is on") : qsTr("A phone is connected");
    }
    readonly property string entryDetail: {
        if (root.state.live === "paused")
            return qsTr("No picture comes from it");
        return root.state.live === "live" ? root.state.shown : root.state.use === "documents" ? qsTr("To scan documents") : qsTr("As a camera");
    }
    property string entry: ""
    readonly property string entryWords: root.entryTitle === "" ? "" : root.entryTitle + "\n" + root.entryDetail
    onEntryWordsChanged: Qt.callLater(root.tell)
    // Once the title and its detail have both changed.
    function tell(): void {
        if (root.entryWords === "") {
            if (root.entry !== "")
                MenuBridge.endOwn(root.entry);
            root.entry = "";
            return;
        }
        const words = {
            kind: "camera",
            title: root.entryTitle,
            subtitle: root.entryDetail,
            actions: [
                {
                    id: "stop",
                    label: qsTr("Stop")
                }
            ]
        };
        if (root.entry !== "")
            MenuBridge.changeOwn(root.entry, words);
        else
            root.entry = MenuBridge.showOwn(words, () => root.stop());
    }
}
