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
//   - a write asked for before the file has a path is made once it has one;
//   - a write the disk refuses is not lost (stability audit ST-C09): its text is kept, the same text asked again is still to be written
//     (FileView alone starts nothing for a text it holds), a newer text takes its place, and it is written once the disk takes it,
//     without a `loaded` for the readers of the file.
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
        command: ["sh", "-c", 'rm -rf "$1"; mkdir -p "$1"; for f in plain kept last early; do printf old > "$1/$f"; done; mkdir "$1/later" "$1/elsewhere"', "sh", root.dir]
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
    // A folder is where each file should be: every write is refused until it is gone.
    StateFile {
        id: healed
        retryFirstMs: 100
        retryMaxMs: 200
    }
    StateFile {
        id: replaced
        retryFirstMs: 100
        retryMaxMs: 200
        // A reader of the file takes what `loaded` brings in place of what it has in memory: it must hear none for a write made again.
        property int heard: 0
        onLoaded: heard++
    }
    // What UTF-8 cannot hold, or a reader leaves out.
    StateFile {
        id: odd
        retryFirstMs: 100
        retryMaxMs: 200
        property int saves: 0
        onSaved: saves++
    }
    Process {
        id: mend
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
                healed.path = root.dir + "/later";
                replaced.path = root.dir + "/elsewhere";
                healed.write("a");
                replaced.write("a");
                root.next();
                return;
            case 8:
                if (!(healed.refusals >= 1 && !healed.writing && replaced.refusals >= 1 && !replaced.writing))
                    return;
                root.check("a refused text is kept", healed.refusedText === "a" && replaced.refusedText === "a");
                root.check("a refusal settles: nobody waits for a disk that says no", healed.settled && replaced.settled);
                // The same text once more: FileView holds it and would start nothing.
                replaced.write("a");
                mend.command = ["rmdir", root.dir + "/later"];
                mend.running = true;
                root.next();
                return;
            case 9:
                if (mend.running || root.read("later") !== "a" || healed.writing)
                    return;
                root.check("it is written once the disk takes it", healed.refusals === 0 && healed.refusedText === null && healed.settled);
                root.check("the same text asked again is still to be written", replaced.refusedText === "a" && root.read("elsewhere") === "");
                replaced.write("b");
                root.next();
                return;
            case 10:
                if (replaced.refusedText !== "b")
                    return;
                mend.command = ["rmdir", root.dir + "/elsewhere"];
                mend.running = true;
                root.next();
                return;
            case 11:
                if (mend.running || root.read("elsewhere") !== "b" || replaced.writing)
                    return;
                root.check("a newer text takes the refused one's place", replaced.refusals === 0 && replaced.refusedText === null);
                root.check("the file's readers heard no `loaded` for it (" + replaced.heard + ")", replaced.heard === 0);
                replaced.write("c");
                root.next();
                return;
            case 12:
                if (replaced.writing || root.read("elsewhere") !== "c")
                    return;
                root.check("and the writes after it are made as before", replaced.settled && replaced.refusals === 0);
                odd.path = root.dir + "/odd";
                odd.write("a\ud800b\ud83d\ude00");
                root.next();
                return;
            case 13:
                if (odd.writing || odd.saves === 0 || odd.next !== null)
                    return;
                root.check("a text with half a pair is written once: " + JSON.stringify(root.read("odd")), odd.refusals === 0 && odd.refusedText === null && root.read("odd").startsWith("a") && root.read("odd").endsWith("b\ud83d\ude00"));
                odd.saves = 0;
                odd.write("\ufeffc");
                root.next();
                return;
            case 14:
                if (odd.writing || odd.saves === 0 || odd.next !== null)
                    return;
                root.check("and one with a byte order mark in front", odd.refusals === 0 && odd.refusedText === null && root.read("odd").endsWith("c"));
                root.finish();
                return;
            }
        }
    }
}
