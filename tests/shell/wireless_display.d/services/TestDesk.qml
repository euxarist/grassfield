pragma Singleton
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io

// Hyprland, the displays and the share picker as services/WirelessDisplay asks for them (tests/shell/wireless_display.sh). Hyprland is a socket of
// this process, asked by the shell's own HyprQuery: an output made or removed there changes `names`, as the displays do.
Singleton {
    id: root

    readonly property string requestPath: Quickshell.env("GF_HARNESS_SOCKET")
    property var names: ["OFF-1"]
    property string activeScreenName: "OFF-1"
    property var asked: []
    // No output is made; how many removals are lost before one works.
    property bool barren: false
    property int deaf: 0
    // What the share picker was told: "output pid", "" for no.
    property var leaves: [""]
    // The process of ours that may ask for the screen, 0 for none.
    property int program: 0
    // What the picker is told: a display is being connected.
    property bool connecting: false

    signal rawEvent(event: var)

    function allowOnce(output: string, pid: int): void {
        root.leaves = root.leaves.concat([output + " " + pid]);
    }
    function forbid(): void {
        root.leaves = root.leaves.concat([""]);
    }

    function answer(request: string): string {
        root.asked = root.asked.concat([request]);
        if (request === "/output create headless GF-WIRELESS") {
            if (root.barren || root.names.indexOf("GF-WIRELESS") >= 0)
                return "no backend";
            root.names = root.names.concat(["GF-WIRELESS"]);
        } else if (request === "/output remove GF-WIRELESS") {
            if (root.deaf > 0) {
                root.deaf--;
                return "busy";
            }
            root.names = root.names.filter(n => n !== "GF-WIRELESS");
        }
        return "ok";
    }

    SocketServer {
        active: true
        path: root.requestPath
        handler: Socket {
            id: peer

            parser: SplitParser {
                splitMarker: ""
                onRead: data => {
                    peer.write(root.answer(data));
                    peer.flush();
                    peer.connected = false;
                }
            }
        }
    }
}
