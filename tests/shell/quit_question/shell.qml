pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.platform
import Grassfield.Ui
import qs.services
import qs.overlay

// The question before an application with several windows quits (docs/specs/menubar.md, App menu), with the real Power, Popups and
// ConfirmDialog and pretend windows, in a dev session (scripts/dev/test.sh: `qs -p tests/shell/quit_question`, offscreen). A window alone
// closes at once; several close nothing before the answer, and the dialog says how many, their first names and how many more; Cancel
// closes none. What the answer closes is tests/unit/tst_quitting.qml: only the compositor's own windows count as open.
// GF_QUIT_SHOT=FILE GF_QUIT_LOOK=light|dark GF_QUIT_WINDOWS=N: draws the question to a picture instead, at QT_SCALE_FACTOR.
ShellRoot {
    id: root

    property var failures: []
    property int closed: 0
    readonly property string shot: Quickshell.env("GF_QUIT_SHOT") || ""

    component Pretend: QtObject {
        property string title: ""
        property string appId: "org.example.Editor"
        function close(): void {
            root.closed++;
        }
    }

    readonly property list<Pretend> windows: [
        Pretend { title: "Rapport annuel 2026, version relue par toute l’équipe avant l’envoi au conseil" },
        Pretend { title: "" },
        Pretend { title: "Notes de réunion" },
        Pretend { title: "Budget" },
        Pretend { title: "Photos" }
    ]

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures.push(name);
    }

    function texts(item: Item): var {
        if (!item || !item.visible)
            return [];
        const t = item as Text;
        let out = t && t.text !== "" ? [t.text] : [];
        for (let i = 0; i < item.children.length; i++)
            out = out.concat(root.texts(item.children[i]));
        return out;
    }

    function play(): void {
        const name = Apps.nameFor("org.example.Editor");
        root.check("a window alone is asked nothing", Power.quitApp([root.windows[0]]) === false && root.closed === 1 && Popups.kind === "");
        root.check("no window, no question", Power.quitApp([]) === false && Popups.kind === "");
        root.closed = 0;
        root.check("five windows ask", Power.quitApp(root.windows.slice(0, 5)) === true && Popups.kind === "confirm" && Popups.data.action === "quitapp");
        root.check("nothing closes before the answer", root.closed === 0);
        const said = root.texts(dialog);
        for (const line of [`Quit “${name}”?`, "Its 5 windows will close.", root.windows[0].title, name, "Notes de réunion", "and 2 more", "Cancel", "Quit"])
            root.check("it says: " + line, said.indexOf(line) >= 0);
        root.check("the fourth window is counted, not named", said.indexOf("Budget") < 0);
        root.check("Quit is the default", Popups.data.destructive === false && !dialog.cancelFirst);
        dialog.rejected();
        root.check("Cancel closes none", root.closed === 0 && Popups.kind === "");
        Popups.confirm("Restart?", "", "Restart", "restart", null, false, "");
        root.check("another question names no window", root.texts(dialog).indexOf("Notes de réunion") < 0);
        Popups.close();
        console.log(root.failures.length === 0 ? "quit-question: PASS" : "quit-question: FAIL: " + root.failures.join("; "));
        Qt.exit(root.failures.length === 0 ? 0 : 1);
    }

    FloatingWindow {
        id: win
        implicitWidth: 340
        implicitHeight: 400

        Rectangle {
            id: stage
            anchors.fill: parent
            color: Appearance.dark ? "#20302a" : "#c9d8cd"

            ConfirmDialog {
                id: dialog
                anchors.centerIn: parent
            }
        }
    }

    Timer {
        interval: 600
        running: true
        onTriggered: {
            if (root.shot === "") {
                root.play();
                return;
            }
            Appearance.dark = Quickshell.env("GF_QUIT_LOOK") === "dark";
            Power.quitApp(root.windows.slice(0, Number(Quickshell.env("GF_QUIT_WINDOWS") || 3)));
            draw.start();
        }
    }

    Timer {
        id: draw
        interval: 900
        onTriggered: stage.grabToImage(result => {
            console.log("quit-question: PASS " + result.saveToFile(root.shot) + " " + win.width + "x" + win.height);
            Qt.exit(0);
        }, Qt.size(win.width * Screen.devicePixelRatio, win.height * Screen.devicePixelRatio))
    }
}
