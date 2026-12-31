pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.search
import qs.services
// The configuration the test makes has shell/search beside this file.
// qmllint disable import
import "search/Files.js" as Files
// qmllint enable import

// The real Search and the real RecentItems on a recently-used.xbel four times the size the helper reads
// (tests/shell/recent_documents_shell.sh; stability audit ST-C03): neither reads the file itself, so its head, which holds
// the newest times, is never listed; a menu that opens on a stale list does not wait for the read; and the helper's answer
// is Files.parseXbel's for the same text.
ShellRoot {
    id: root

    property var failures: []

    function check(name: string, ok: bool): void {
        if (!ok) {
            failures.push(name);
            console.log("  not so: " + name);
        }
    }

    function base(path: string): string {
        return Files.baseName(path);
    }

    readonly property string script: Quickshell.shellPath("search/recent-documents.py")
    readonly property string xbel: Apps.dataHome + "/recently-used.xbel"
    readonly property string parityPath: Quickshell.env("PROBE_PARITY")
    property string parityAnswer: ""
    property bool parityDone: false

    Search {
        id: search
    }

    // How long the GUI thread went without running this timer, beyond its interval.
    property real lastTick: 0
    property int longest: 0

    Timer {
        interval: 10
        repeat: true
        running: true
        onTriggered: {
            const now = Date.now();
            if (root.lastTick > 0)
                root.longest = Math.max(root.longest, now - root.lastTick - interval);
            root.lastTick = now;
        }
    }

    FileView {
        id: parityView
        path: root.parityPath
        blockLoading: true
        printErrors: false
    }

    Process {
        id: parityRun
        command: Files.recentCommand(root.script, root.parityPath, Apps.searchRoot)
        stdout: StdioCollector {
            onStreamFinished: {
                root.parityAnswer = text;
                root.parityDone = true;
            }
        }
    }

    // As an application does when it opens a file: one more bookmark at the end of the list.
    Process {
        id: append
        command: ["sh", "-c", "printf '%s\\n' \"<bookmark href=\\\"file://$2/fresh.txt\\\" modified=\\\"2026-06-01T00:00:00Z\\\"></bookmark>\" >>\"$1\"", "sh", root.xbel, Apps.searchRoot]
    }

    property int step: 0
    property int waited: 0
    // Each step: what it waits for, then what it checks and starts.
    readonly property var steps: [{
            until: () => RecentItems.documentParses >= 1 && search.recentList.length > 0,
            then: () => {
                const menu = RecentItems.documentList;
                const found = search.recentList;
                console.log("probe: the longest stop of the GUI thread while the file was read: " + root.longest + " ms");
                root.check("the menu's list: the 400 newest of the file's end (" + menu.length + ", first " + (menu.length > 0 ? root.base(menu[0].path) : "none") + ")", menu.length === 400 && root.base(menu[0].path) === "tail299.txt");
                root.check("the menu's list: nothing of the file's head", !menu.some(d => root.base(d.path).startsWith("head")) && menu.filter(d => root.base(d.path).startsWith("tail")).length === 300);
                root.check("Search's list: the same", found.length === 400 && root.base(found[0].path) === "tail299.txt" && !found.some(d => root.base(d.path).startsWith("head")));
                root.check("the applications of a bookmark came with it", menu[0].apps.length === 1 && menu[0].apps[0].cmd === "gedit" && menu[0].mime === "text/plain");
                root.check("the Recents menu lists the newest", RecentItems.documents.length > 0 && root.base(RecentItems.documents[0].path) === "tail299.txt");
                root.check("the list is not stale", !RecentItems.documentsStale);
                append.running = true;
            }
        }, {
            until: () => RecentItems.documentsStale,
            then: () => {
                // A menu opens before the changes have settled: it shows what is in memory, and the read starts.
                const rows = RecentItems.menu();
                root.check("a menu that opens on a stale list does not wait for the file", !rows.some(r => r.path !== undefined && root.base(r.path) === "fresh.txt") && rows.some(r => r.path !== undefined && root.base(r.path) === "tail299.txt"));
            }
        }, {
            until: () => RecentItems.documents.length > 0 && root.base(RecentItems.documents[0].path) === "fresh.txt" && search.recentList.length > 0 && root.base(search.recentList[0].path) === "fresh.txt",
            then: () => {
                root.check("the new document then leads the menu", RecentItems.menu().some(r => r.path !== undefined && root.base(r.path) === "fresh.txt"));
                root.check("one read for the change, none while nothing changes", RecentItems.documentParses === 2 && !RecentItems.documentsStale);
                parityRun.running = true;
            }
        }, {
            until: () => root.parityDone,
            then: () => {
                const here = Files.parseXbel(parityView.text(), Apps.searchRoot);
                const there = Files.parseRecentAnswer(root.parityAnswer, Apps.searchRoot);
                root.check("the fixture holds documents (" + here.length + ")", here.length >= 8);
                root.check("the helper's answer is Files.parseXbel's", there !== null && JSON.stringify(there) === JSON.stringify(here));
                if (there === null || JSON.stringify(there) !== JSON.stringify(here))
                    console.log("  here:  " + JSON.stringify(here).slice(0, 1500) + "\n  there: " + JSON.stringify(there).slice(0, 1500));
                root.check("an answer that is not one is refused", Files.parseRecentAnswer("", Apps.searchRoot) === null && Files.parseRecentAnswer("[]", Apps.searchRoot) === null && Files.parseRecentAnswer("{\"v\":2,\"documents\":[]}", Apps.searchRoot) === null);
            }
        }]

    Timer {
        interval: 25
        repeat: true
        running: true
        onTriggered: {
            if (root.step >= root.steps.length) {
                running = false;
                console.log("recent-documents-shell: " + (root.failures.length === 0 ? "PASS" : "FAIL " + root.failures.join("; ")));
                Qt.exit(root.failures.length === 0 ? 0 : 1);
            } else if (root.steps[root.step].until()) {
                root.waited = 0;
                root.steps[root.step++].then();
            } else if (++root.waited > 1200) {
                running = false;
                console.log("recent-documents-shell: FAIL step " + root.step + " did not end (reads " + RecentItems.documentParses + ", stale " + RecentItems.documentsStale + ", the menu's list " + RecentItems.documentList.length + ", Search's " + search.recentList.length + ", longest stop " + root.longest + " ms)");
                Qt.exit(1);
            }
        }
    }
}
