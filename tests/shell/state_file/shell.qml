import QtQuick
import Quickshell
import Quickshell.Io
import qs.lib

// StateFile (shell/lib): a write while another one runs never waits for it (report of 2026-12-28: a menu bar stopped 17 s behind a busy disk).
//   - FileView itself waits there: its `saved` comes inside the second setText() (the control: what StateFile is for);
//   - StateFile takes the second and the third text without a `saved` inside the call, and the file ends with the last one;
//   - the text the file has already starts nothing and blocks nothing after it;
//   - a write that fails lets the next one through;
//   - what waits when the shell ends is written;
//   - a write asked for while the file is being read (inside `loaded`) does not stop the next ones, which FileView's own way did (the control);
//   - `settled` never comes before the last text is on the disk (a video waits for it: WallpaperVideo);
//   - a write asked for before the file has a path is made once it has one.
// Prints "state-file: PASS" or the failures.
ShellRoot {
    id: root

    readonly property string dir: Quickshell.env("XDG_RUNTIME_DIR") + "/state-file"
    property var failures: []
    property int step: 0
    property real at: Date.now()
    property int saved: 0
    property int settles: 0
    property int plainSaved: 0

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures = root.failures.concat([name]);
    }
    function finish(): void {
        console.log(root.failures.length === 0 ? "state-file: PASS" : "state-file: FAIL " + root.failures.join("; "));
        Qt.exit(root.failures.length === 0 ? 0 : 1);
    }
    function next(): void {
        root.step++;
        root.at = Date.now();
    }

    Process {
        id: prepare
        running: true
        command: ["sh", "-c", 'rm -rf "$1"; mkdir -p "$1"; for f in plain kept last early; do printf old > "$1/$f"; done', "sh", root.dir]
        onExited: {
            plain.path = root.dir + "/plain";
            kept.path = root.dir + "/kept";
            refused.path = root.dir;
            root.next();
        }
    }
    FileView {
        id: plain
        printErrors: false
        onSaved: root.plainSaved++
    }
    StateFile {
        id: kept
        onSaved: root.saved++
        // Each time it says that everything is written, the last text is on the disk (step 0: nothing was asked yet).
        onSettledChanged: {
            if (!settled || root.step === 0)
                return;
            root.settles++;
            root.check("settled means written", root.read("kept") === (root.step < 3 ? "3" : "4"));
        }
    }
    // A folder where the file should be: every write fails.
    StateFile {
        id: refused
        property int failed: 0
        onSaveFailed: failed++
    }
    // Writes as it is read, as a service that puts its file in order does.
    StateFile {
        id: early
        onLoaded: early.write("in order")
        onSettledChanged: {
            if (settled && root.step > 0)
                root.check("settled means written, inside loaded too", root.read("early") === (root.step < 7 ? "in order" : "after"));
        }
    }
    FileView {
        id: earlyPlain
        property int saves: 0
        printErrors: false
        onLoaded: earlyPlain.setText("in order")
        onSaved: saves++
    }
    StateFile {
        id: late
    }
    Component {
        id: leaving
        StateFile {}
    }
    property StateFile gone: null
    FileView {
        id: reader
        blockAllReads: true
        printErrors: false
    }
    function read(name: string): string {
        reader.path = "";
        reader.path = root.dir + "/" + name;
        reader.reload();
        return reader.text();
    }

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            if (Date.now() - root.at > 10000) {
                root.check("finished in time (step " + root.step + ")", false);
                root.finish();
                return;
            }
            const big = "x".repeat(4000000);
            switch (root.step) {
            case 1:
                if (plain.path === "" || kept.path === "")
                    return;
                plain.setText("1" + big);
                plain.setText("2");
                root.check("the control: FileView waits for the write before", root.plainSaved === 1);
                kept.write("1" + big);
                kept.flush();
                kept.write("2" + big);
                kept.flush();
                kept.write("3");
                kept.flush();
                root.check("no write waited for another", root.saved === 0 && kept.writing && kept.next === "3");
                root.next();
                return;
            case 2:
                if (kept.writing)
                    return;
                root.check("two writes for three texts (" + root.saved + ")", root.saved === 2);
                root.check("the last text wins", root.read("kept") === "3");
                kept.write("3");
                root.check("the same text again starts nothing", !kept.writing);
                kept.write("4");
                refused.write("a");
                refused.flush();
                refused.write("b");
                root.next();
                return;
            case 3:
                if (kept.writing || refused.writing)
                    return;
                root.check("a write after it is made", root.read("kept") === "4");
                root.check("it settled once for each quiet moment (" + root.settles + ")", root.settles === 2);
                root.check("a failure lets the next one through (" + refused.failed + ")", refused.failed === 2);
                root.gone = leaving.createObject(root, {path: root.dir + "/last"}) as StateFile;
                root.next();
                return;
            case 4:
                if (root.gone.path === "")
                    return;
                root.gone.write("1" + big);
                root.gone.write("the last words");
                root.gone.destroy();
                root.next();
                return;
            case 5:
                if (Date.now() - root.at < 1000)
                    return;
                root.check("what waited at the end is written", root.read("last") === "the last words");
                early.path = root.dir + "/early";
                earlyPlain.path = root.dir + "/plain";
                late.write("before the path");
                root.next();
                return;
            case 6:
                if (Date.now() - root.at < 500)
                    return;
                root.check("the control: FileView forgets a write begun inside loaded", earlyPlain.saves === 0);
                root.check("a write inside loaded is made and ends", !early.writing && root.read("early") === "in order");
                early.write("after");
                late.path = root.dir + "/late";
                root.next();
                return;
            case 7:
                if (Date.now() - root.at < 500)
                    return;
                root.check("the next write is made", !early.writing && root.read("early") === "after");
                root.check("a write before the path is made once there is one", !late.writing && root.read("late") === "before the path");
                root.finish();
                return;
            }
        }
    }
}
