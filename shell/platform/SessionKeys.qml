import qs.lib
import QtQuick
import Quickshell.Io
import Grassfield.Ui

// The session's shortcuts, asked once from the compositor: the keys it really has, named as they are printed on the keyboard in use
// (docs/specs/shortcuts.md KS12). The Keyboard Shortcuts and Help sheets show them, and an application's menu for its Back and Forward
// (BridgeMenu.qml), so none can name a key that does nothing.
Item {
    id: root

    visible: false

    // [{keys: "Super + Shift + Q", description}] (Bindings.fromBinds), empty until `answered`, and without Hyprland.
    readonly property var list: root.whole ? Bindings.fromBinds(root.binds, Bindings.signs(root.signs, [root.layout])[root.layout] ?? null) : []
    property bool answered: false

    // Stability audit ST-C08: the signs of the keys were read in place, on the interface's thread, by the first sheet or menu that asked
    // for the list. The file is read beside it now, and the list waits for both it and the compositor, so no key is first named as on
    // another keyboard: the list is made (`whole`), then `answered` says so, as before.
    property bool replied: false
    // The text of keysigns.lua, "" until it is read and when it cannot be (the keys are then named by their codes).
    property string signs: ""
    property bool signsRead: false
    property bool whole: false
    function settle(): void {
        if (!root.replied || !root.signsRead || root.answered)
            return;
        root.whole = true;
        root.answered = true;
    }

    // What the compositor answered (`hyprctl binds -j`), "" until then.
    property string binds: ""
    // The input source in use, else the first one.
    readonly property string layout: Bindings.layoutName(InputSource.sources[Math.max(0, InputSource.activeIndex)])

    // The installed session keeps hypr/ beside shell/ (/usr/share/grassfield), the repository under config/.
    FileView {
        id: signsFile
        path: Mode.shellDir + (Mode.dev ? "/../config/hypr/grassfield/" : "/../hypr/grassfield/") + "keysigns.lua"
        printErrors: false
        onLoaded: {
            root.signs = signsFile.text();
            root.signsRead = true;
            root.settle();
        }
        onLoadFailed: {
            root.signsRead = true;
            root.settle();
        }
    }

    Component {
        id: hyprQuery
        HyprQuery {}
    }

    Component.onCompleted: {
        const path = Compositor.requestPath;
        if (path === "") {
            root.replied = true;
            root.settle();
            return;
        }
        const query = hyprQuery.createObject(root, {path: path, line: "j/binds"}) as HyprQuery;
        query.answered.connect(reply => {
            root.binds = reply;
            root.replied = true;
            root.settle();
        });
    }
}
