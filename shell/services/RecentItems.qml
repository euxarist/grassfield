pragma Singleton
import qs.lib
import QtQuick
import Quickshell
import Quickshell.Io
import "RecentItemsLogic.js" as Logic
import "../search/Files.js" as Files // layering-exception: GF-087
import "../dock/DockModel.js" as DockModel // layering-exception: GF-087

// Recent Items of the Grassfield menu: the applications the shell launched (every
// launch goes through Apps.launch: Dock, Apps, Search, menus) and the recently used documents (recently-used.xbel, read
// only: other applications share it). Clear Menu empties the applications and hides the documents used before it,
// without touching that file. State: $GRASSFIELD_STATE_HOME or $XDG_STATE_HOME/grassfield/recent-items.json (0600).
Singleton {
    id: root

    // Settings > Menu Bar > Recent items; 0 hides the submenu.
    readonly property int max: Settings.menubarRecentItems
    readonly property string home: Quickshell.env("HOME")
    // Documents outside this root ($HOME; in a dev session never $HOME, see Apps.searchRoot) are not listed.
    readonly property string filesRoot: Apps.searchRoot
    // Dev session: the dev apps-home, never the owner's recent files.
    readonly property string dataHome: Apps.dataHome
    readonly property string stateDir: Mode.stateDir
    readonly property string statePath: stateDir + "/recent-items.json"

    property var state: ({apps: [], clearedAt: 0})
    property var documentList: []
    // The state file was read (or could not be). Launches made before that wait in `early` ({id, at}): written at once they
    // would replace the file with that one launch, and the read would then put the old list back in memory.
    property bool stateRead: false
    property var early: []

    function stateLoaded(state: var): void {
        root.state = state;
        if (root.stateRead)
            return;
        root.stateRead = true;
        const waited = root.early;
        root.early = [];
        for (const l of waited)
            root.state = Logic.withLaunch(root.state, l.id, l.at, 50);
        if (waited.length > 0)
            root.save();
    }

    readonly property var applications: {
        void Apps.revision;
        // Named in the shell's language (Apps.displayName).
        return Logic.applications(root.state, root.max, id => {
            const entry = Apps.lookup(id);
            return entry ? {name: Apps.displayName(entry)} : null;
        });
    }
    readonly property var documents: Logic.documents(root.documentList, root.state, root.max)

    // The documents `entry` (a desktop entry) opened, for its Dock menu (RecentItemsLogic.documentsForApp).
    function documentsFor(entry: var, max: int): var {
        if (!entry)
            return [];
        root.freshDocuments();
        const args = DockModel.entryArgs(entry);
        return Logic.documentsForApp(root.documentList, {name: entry.name ? String(entry.name) : "", cmd: args.length > 0 ? String(args[0]) : ""}, root.state, max);
    }

    // The submenu rows of the Grassfield menu (PopupMenu model).
    function menu(): var {
        root.freshDocuments();
        return Logic.menu(root.applications, root.documents, {
            applications: qsTr("Apps"),
            documents: qsTr("Documents"),
            clear: qsTr("Clear Menu"),
            none: qsTr("Nothing Recent Yet")
        });
    }

    function clear(): void {
        root.state = Logic.cleared(root.state, Date.now());
        save();
    }

    function save(): void {
        if (stateFile.path !== "")
            stateFile.write(JSON.stringify(root.state));
    }

    Connections {
        target: Apps

        function onLaunched(appId: string): void {
            if (!root.stateRead) {
                root.early = root.early.concat([{id: appId, at: Date.now()}]);
                return;
            }
            root.state = Logic.withLaunch(root.state, appId, Date.now(), 50);
            root.save();
        }
    }

    Process {
        id: prepare
        // Bounded (stability audit ST-C07): what follows waits for its end. Cut, the file is read all the same (it fails: the defaults).
        running: true
        command: ["timeout", "-k", "1", "10", "sh", "-c", "umask 077; mkdir -p -m 700 \"$1\"; chmod 700 \"$1\"; [ -e \"$2\" ] || install -m 600 /dev/null \"$2\"; chmod 600 \"$2\"", "sh", root.stateDir, root.statePath]
        onRunningChanged: {
            if (!running)
                stateFile.path = root.statePath;
        }
    }

    StateFile {
        id: stateFile
        onLoaded: {
            try {
                root.stateLoaded(Logic.normalize(JSON.parse(stateFile.text() || "{}")));
            } catch (e) {
                root.stateLoaded(Logic.normalize(null));
            }
        }
        // An unreadable file: the launches go on from what is in memory.
        onLoadFailed: root.stateLoaded(root.state)
    }

    // The documents (recently-used.xbel: GTK applications rewrite it at every file they open, and nothing caps its size) are
    // read and parsed by search/recent-documents.py, in a process of its own: read whole and parsed here with regular
    // expressions, a large file stopped the GUI thread for seconds, and the menu that asked for it waited for the read
    // (stability audit ST-C03). A change marks them stale; they are read once the changes have settled (xbelSettle), or at
    // once when a menu that lists them opens (menu(), documentsFor()): that menu shows the list in memory and takes the new
    // one when it arrives.
    property bool documentsStale: true
    // The reads made (tests).
    property int documentParses: 0
    // The helper's answer was not one (once in the log): the list in memory stays.
    property bool documentsWarned: false

    function freshDocuments(): void {
        // Later: this is called from bindings, which must not change what they read.
        if (root.documentsStale)
            Qt.callLater(root.readDocuments);
    }

    function readDocuments(): void {
        // A read that runs has an older file: the one after it (xbelSettle, restarted when it ends) has this one.
        if (!root.documentsStale || recentRead.running)
            return;
        xbelSettle.stop();
        root.documentsStale = false;
        recentRead.running = true;
    }

    function documentsRead(text: string): void {
        const list = Files.parseRecentAnswer(text, root.filesRoot);
        if (list === null) {
            if (!root.documentsWarned)
                console.warn("recent items: the recent documents could not be read; the list stays as it was");
            root.documentsWarned = true;
            return;
        }
        root.documentParses++;
        root.documentList = list;
    }

    // Watches the file; never reads it (preload off, no text()).
    FileView {
        id: recentFile
        path: root.dataHome + "/recently-used.xbel"
        preload: false
        printErrors: false
        watchChanges: true
        onFileChanged: {
            root.documentsStale = true;
            xbelSettle.restart();
        }
    }

    Process {
        id: recentRead
        command: Files.recentCommand(Quickshell.shellPath("search/recent-documents.py"), recentFile.path, root.filesRoot)
        stdout: StdioCollector {
            onStreamFinished: root.documentsRead(text)
        }
        onRunningChanged: {
            // The file changed while it was read.
            if (!running && root.documentsStale)
                xbelSettle.restart();
        }
    }

    Timer {
        id: xbelSettle
        interval: 2000
        running: true
        onTriggered: root.readDocuments()
    }
}
