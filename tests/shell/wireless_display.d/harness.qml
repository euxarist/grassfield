pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import qs.overlay
import qs.platform
import qs.services

// TestDesk is the harness's own singleton, staged into the services (services/TestDesk.qml); qmllint reads the shipped module.
// qmllint disable unqualified

// A wireless display as the shell runs it (tests/shell/wireless_display.sh): the service and its panel on a pretend cast-helper. Each step does
// something and waits for what must come of it. After each connection the same is asked (`off`): the output is gone, the entry of the menu bar
// is gone, no leave is left at the share picker, and with the panel closed no program runs.
// Prints "wireless-display: PASS" or FAIL and the first failure.
ShellRoot {
    id: root

    property string failure: ""
    property int step: -1
    property bool done: false
    property real since: 0
    property var words: []
    property int before: 0
    property real at: 0
    // The pretend programs that run, by the kernel.
    property int alive: -1
    readonly property WirelessDisplayPanel panel: loader.item as WirelessDisplayPanel
    readonly property bool there: TestDesk.names.indexOf("GF-WIRELESS") >= 0
    readonly property var entries: Object.values(MenuBridge.ongoing.items).filter(e => e.kind === "display")

    function find(item: Item, test: var): Item {
        if (!item)
            return null;
        if (test(item))
            return item;
        for (let i = 0; i < item.children.length; i++) {
            const found = root.find(item.children[i], test);
            if (found !== null)
                return found;
        }
        return null;
    }
    function text(name: string): string {
        const t = root.find(root.panel, i => i.objectName === name && i.visible) as Text;
        return t ? t.text : "";
    }
    function button(words: string): Button {
        return root.find(root.panel, i => i instanceof Button && i.text === words && i.visible) as Button;
    }
    function code(words: string): void {
        const field = root.find(root.panel, i => i.objectName === "code") as TextField;
        field.text = words;
        root.press("Connect");
    }
    function press(words: string): void {
        const b = root.button(words);
        if (b !== null && b.enabled)
            b.clicked();
        else
            root.fail("no button “" + words + "”");
    }
    function fail(what: string): void {
        if (root.failure === "")
            root.failure = what;
    }
    function connectTo(id: string, mode: string): void {
        TestDesk.asked = [];
        TestDesk.leaves = [];
        root.panel.chosen = id;
        root.panel.mode = mode;
        root.press("Connect");
    }
    function off(): bool {
        return WirelessDisplay.phase === "" && !root.there && !WirelessDisplay.stray && root.entries.length === 0 && TestDesk.leaves[TestDesk.leaves.length - 1] === "" && WirelessDisplay.receivers.every(r => r.id !== "sonos");
    }
    // Disconnected, the panel closed: nothing runs.
    function quiet(): bool {
        return root.off() && Popups.kind === "" && !WirelessDisplay.up && root.alive === 0 && TestDesk.program === 0 && !TestDesk.connecting;
    }
    function open(): void {
        WirelessDisplay.open();
    }
    // How many of the pretend receivers are listed: two speak AirPlay alone.
    property int shown: 15
    readonly property bool listed: root.panel !== null && root.panel.view === "choose" && WirelessDisplay.ready && WirelessDisplay.receivers.length === root.shown
    function rows(): var {
        const list = root.find(root.panel, i => i.objectName === "receiverList") as ListView;
        return list ? list.contentItem.children.filter(i => i.Accessible.role === Accessible.ListItem).map(i => i.Accessible.name) : [];
    }
    // The pretend doubletake comes, goes, and is in a package repository or not.
    function setParts(there: bool, offered: bool): void {
        parts.command = ["sh", "-c", (there ? "touch" : "rm -f") + " \"$GRASSFIELD_DOUBLETAKE\"; " + (offered ? "touch" : "rm -f") + " \"$PACMAN_HAS/doubletake\"; chmod -f +x \"$GRASSFIELD_DOUBLETAKE\"; :"];
        parts.running = true;
    }

    // A failure with the panel closed (it closes while one connects).
    function trial(id: string, said: string): var {
        return [
            [id + ": the panel lists the receivers", () => root.open(), () => root.listed],
            [id + ": the panel says why, everything is given back, and the list is there again", () => root.connectTo(id, "extend"),
                () => root.off() && root.listed && root.panel.chosen === id && root.text("reason").indexOf(said) >= 0 && (id === "far") === (root.text("reason").indexOf("47840") >= 0) && TestDesk.asked.indexOf("/output create headless GF-WIRELESS") >= 0],
            [id + ": closed, nothing runs", () => Popups.close(), () => root.quiet() && WirelessDisplay.failure === null]
        ];
    }

    readonly property var plan: [
        ["what a shell that died left behind is removed at the start, and nothing runs", () => {}, () => root.quiet() && TestDesk.asked.length === 1 && WirelessDisplay.program !== ""],
        ["the panel says it looks, then lists what can show a display and nothing else", () => root.open(), () => root.listed && root.alive === 1],
        ["a receiver is chosen, the first one; the words say the delay", () => {}, () => root.panel.current === 0 && root.panel.message.indexOf("not for a game") > 0 && root.button("Connect").enabled],
        ["where the sound goes is said before, for the one that is chosen", () => root.panel.chosen = "good", () => root.text("soundText").indexOf("All the sound of this computer goes there") === 0],
        ["... and stays here for a television without Google Cast", () => root.panel.chosen = "far", () => root.text("soundText") === "The sound stays on this computer."],
        ["two with the same name are told apart", () => root.panel.go(20), () => root.rows().filter(r => /^Twin, TV · Google Cast · ends in (0A1B|9C8D)$/.test(r)).length === 2],
        ["closed: the search and the program end", () => Popups.close(), () => root.quiet() && WirelessDisplay.receivers.length === 0],

        ["Extend: a display of its own, then the picture", () => root.open(), () => root.listed],
        ["Extend: on", () => root.connectTo("good", "extend"), () => WirelessDisplay.on && root.there],
        ["Extend: the rule, then the output; the share is given at the click for that output and that program", () => {},
            () => TestDesk.asked[0].indexOf("/eval hl.monitor({ output = \"GF-WIRELESS\"") === 0 && TestDesk.asked[1] === "/output create headless GF-WIRELESS" && TestDesk.asked.length === 2
                && TestDesk.leaves.length === 1 && /^GF-WIRELESS [1-9][0-9]*$/.test(TestDesk.leaves[0]) && pids.text().indexOf("run " + TestDesk.leaves[0].split(" ")[1] + "\n") >= 0
                && String(TestDesk.program) === TestDesk.leaves[0].split(" ")[1] && !TestDesk.connecting],
        ["Extend: the panel says so, with Disconnect", () => {}, () => root.panel.view === "on" && root.panel.message.indexOf("“Living Room”") === 0 && root.panel.message.indexOf("All the sound of this computer goes there, calls included.") > 0 && root.button("Disconnect") !== null && root.button("Connect") === null],
        ["Extend: its word whole, in place of the shorter one before", () => {}, () => root.button("Disconnect").width >= root.button("Disconnect").implicitWidth],
        ["Extend: the panel closed, the connection stays, in the menu bar", () => Popups.close(), () => Popups.kind === "" && WirelessDisplay.on && root.alive === 1 && root.entries.length === 1 && root.entries[0].stays && root.entries[0].actions[0].id === "disconnect"],
        ["Extend: the configuration read again gets the rule again", () => TestDesk.rawEvent({name: "configreloaded"}), () => TestDesk.asked.length === 3 && TestDesk.asked[2].indexOf("/eval hl.monitor(") === 0],
        ["Extend: Disconnect in the menu bar gives everything back", () => MenuBridge.ongoingAction(root.entries[0].id, "disconnect"), () => root.quiet() && root.words.length === 0],

        ["Mirror: the display looked at, and nothing is made", () => root.open(), () => root.listed],
        ["Mirror: on", () => root.connectTo("good", "mirror"), () => WirelessDisplay.on && TestDesk.asked.length === 0 && TestDesk.leaves[0].indexOf("OFF-1 ") === 0],
        ["Mirror: Disconnect in the panel, then the list again", () => root.press("Disconnect"), () => root.off() && root.listed && root.text("reason") === ""],
        ["Mirror: connected at once again", () => root.connectTo("good", "mirror"), () => WirelessDisplay.on],
        ["Mirror: Disconnect by its call", () => WirelessDisplay.disconnectNow(), () => root.off() && root.listed],
        ["closed", () => Popups.close(), () => root.quiet()],

        ["a code: asked by the receiver", () => root.open(), () => root.listed],
        ["a code: its field", () => root.connectTo("asks", "extend"), () => WirelessDisplay.phase === "pairing" && root.panel.view === "code" && root.panel.message === "Type the code shown on “Bedroom <b>TV</b>”." && TestDesk.connecting],
        ["a code: the wrong one, and it says so", () => root.code("0000"), () => WirelessDisplay.phase === "pairing" && WirelessDisplay.codeRefused && TestDesk.connecting],
        ["a code: the right one; the share is given again at that click; the sound stays here", () => {
                TestDesk.leaves = [];
                root.code("1234");
            }, () => WirelessDisplay.on && TestDesk.leaves.length === 1 && TestDesk.leaves[0].indexOf("GF-WIRELESS ") === 0 && root.panel.message.indexOf("The sound stays on this computer.") > 0],
        ["a code: Disconnect", () => WirelessDisplay.disconnectNow(), () => root.off()],
        ["closed", () => Popups.close(), () => root.quiet()]
    ].concat(root.trial("refuses", "did not take the picture"), root.trial("far", "open the UDP ports 47840-47849 to your local network"), root.trial("unshared", "the screen was not shared"), root.trial("vanishes", "does not answer any more"), root.trial("ends", "ended the connection"),
        root.trial("needs", "gst-plugin-va"), root.trial("silent", "took too long"), [
        ["the program for AirPlay goes while the panel is open", () => root.open(), () => root.listed],
        ["gone", () => root.setParts(false, true), () => !parts.running],
        ["it is looked for just before: said, and the engine was asked nothing", () => {
                root.before = pids.text().split("\"start\"").length;
                root.connectTo("far", "mirror");
            }, () => root.off() && root.listed && root.text("reason") === "“Far” needs one more piece of software. Settings installs it." && root.button("Open Settings…") !== null
                && TestDesk.leaves.every(l => l === "") && pids.text().split("\"start\"").length === root.before],
        ["it cannot be installed any more", () => root.setParts(false, false), () => !parts.running],
        ["said, with nothing to press that would not help; the televisions that need it go", () => {
                root.shown = 13;
                root.connectTo("far", "mirror");
            }, () => root.off() && root.listed && root.text("reason") === "“Far” needs software that is not on this computer: doubletake." && root.button("Open Settings…") === null],
        ["closed", () => Popups.close(), () => root.quiet()],
        ["the televisions that need it are not listed", () => root.open(), () => root.listed && WirelessDisplay.receivers.every(r => r.cast)],
        ["closed; it is there again", () => {
                Popups.close();
                root.shown = 15;
                root.setParts(true, false);
            }, () => root.quiet() && !parts.running]
    ], ["floods", "endless"].reduce((plan, id) => plan.concat([
        [id + ": the panel lists", () => root.open(), () => root.listed],
        [id + ": an engine that says too much is stopped at once, and everything given back", () => {
                root.connectTo(id, "extend");
                root.at = Date.now();
            }, () => root.off() && root.alive === 0 && WirelessDisplay.broken && root.text("reason").indexOf("stopped") > 0 && Date.now() - root.at < 3000],
        [id + ": closed", () => Popups.close(), () => root.quiet()]
    ]), []), [
        ["a crash: the panel lists", () => root.open(), () => root.listed],
        ["a crash: said, everything given back, and nothing starts again by itself", () => root.connectTo("crashes", "extend"), () => root.off() && root.alive === 0 && WirelessDisplay.broken && root.text("reason").indexOf("stopped") > 0 && root.button("Connect") === null],
        ["a crash: Try Again", () => root.press("Try Again"), () => root.listed && root.text("reason") === ""],
        ["one that does not end when it is told to: Disconnect", () => root.connectTo("stuck", "extend"), () => WirelessDisplay.on],
        ["it is ended", () => {
                Popups.close();
                WirelessDisplay.disconnectNow();
            }, () => root.quiet()],

        ["the receiver goes while the panel is closed", () => root.open(), () => root.listed],
        ["it is said in a few words", () => {
                root.words = [];
                root.connectTo("vanishes", "extend");
                gone.restart();
            }, () => root.quiet() && root.words.length === 1 && root.words[0] === "“Vanishes” is disconnected/display"],
        ["a failure before the picture comes back to the panel", () => root.open(), () => root.listed],
        ["with its reason", () => {
                root.connectTo("silent", "extend");
                Popups.close();
            }, () => root.off() && Popups.kind === "wirelessDisplay" && root.text("reason").indexOf("took too long") > 0],
        ["the output is not made", () => {
                TestDesk.barren = true;
                Popups.close();
                root.open();
            }, () => root.listed],
        ["Mirror is proposed, and the program was not asked", () => root.connectTo("good", "extend"), () => root.off() && root.listed && root.text("reason").indexOf("Mirror may still work") > 0 && TestDesk.leaves.every(l => l === "")],
        ["a removal that is lost is asked again", () => {
                TestDesk.barren = false;
                TestDesk.deaf = 2;
                root.connectTo("good", "extend");
            }, () => WirelessDisplay.on],
        ["until the output is gone", () => WirelessDisplay.disconnectNow(), () => root.off() && TestDesk.asked.filter(r => r === "/output remove GF-WIRELESS").length === 3],
        ["the session locked: nothing is connected", () => {
                SessionState.locked = true;
                TestDesk.leaves = [""];
                WirelessDisplay.connectTo("good", "extend");
            }, () => root.off() && TestDesk.leaves.length === 1],
        ["the end", () => {
                SessionState.locked = false;
                Popups.close();
            }, () => root.quiet()]
    ])

    // Popups are closed by the Overlay, which is not here: the panel, loaded as it loads it.
    FloatingWindow {
        visible: true
        implicitWidth: 800
        implicitHeight: 700

        Loader {
            id: loader
            active: Popups.kind === "wirelessDisplay"
            sourceComponent: WirelessDisplayPanel {}
        }
    }

    Timer {
        id: gone
        interval: 200
        onTriggered: Popups.close()
    }

    Connections {
        target: WirelessDisplay
        function onSaid(text: string, symbol: string): void {
            root.words = root.words.concat([text + "/" + symbol]);
        }
    }

    Process {
        id: parts
    }

    FileView {
        id: pids
        path: Quickshell.env("CAST_LOG")
        watchChanges: true
        blockLoading: true
        onFileChanged: reload()
        printErrors: false
    }

    Process {
        id: count
        running: true
        command: ["sh", "-c", "while sleep 0.1; do n=0; for p in $(sed -n 's/^run //p' \"$CAST_LOG\"); do [ -d /proc/$p ] && n=$((n + 1)); done; echo $n; done"]
        stdout: SplitParser {
            onRead: line => root.alive = parseInt(line, 10)
        }
    }

    Component.onCompleted: TestDesk.names = ["OFF-1", "GF-WIRELESS"]

    Timer {
        interval: 25
        running: !root.done
        repeat: true
        onTriggered: {
            const now = Date.now();
            if (root.step >= 0) {
                const s = root.plan[root.step];
                if (s[2]()) {
                    console.info("wireless-display: ok " + s[0]);
                } else if (now - root.since > 12000) {
                    root.fail(s[0]);
                    console.info("wireless-display: BAD " + s[0] + " phase=" + WirelessDisplay.phase + " names=" + TestDesk.names + " alive=" + root.alive + " popup=" + Popups.kind + " up=" + WirelessDisplay.up
                        + " ready=" + WirelessDisplay.ready + " receivers=" + WirelessDisplay.receivers.length + " failure=" + JSON.stringify(WirelessDisplay.failure) + " leaves=" + JSON.stringify(TestDesk.leaves)
                        + " asked=" + JSON.stringify(TestDesk.asked) + " view=" + root.panel?.view + " message=" + root.panel?.message + " entries=" + root.entries.length + " words=" + root.words);
                } else {
                    return;
                }
            }
            root.step++;
            root.since = now;
            if (root.failure !== "" || root.step === root.plan.length) {
                root.done = true;
                console.info("wireless-display: " + (root.failure === "" ? "PASS " + root.plan.length + " steps" : "FAIL " + root.failure));
                Qt.quit();
                return;
            }
            try {
                root.plan[root.step][1]();
            } catch (e) {
                root.fail(root.plan[root.step][0] + ": " + e);
            }
        }
    }
}
