pragma ComponentBehavior: Bound
import QtQuick
import Qt.labs.platform as Platform

// The window's menus in the global menu bar (T1: ADR-0008), exported by Qt through DBusMenu; Main.qml creates it only while the
// registrar is there. Every item runs the same action as the window's own controls and keys.
Platform.MenuBar {
    id: bar

    // Main.qml.
    required property var win
    // The text that has the keyboard (the search, a site, a user name), or null: never a password's field.
    readonly property var editor: bar.win.editor

    Platform.Menu {
        title: qsTr("File")

        Platform.MenuItem {
            text: qsTr("New Password…")
            shortcut: "Ctrl+N"
            enabled: bar.win.ready && !bar.win.asking
            onTriggered: bar.win.compose()
        }
        Platform.MenuItem {
            text: qsTr("New One-Time Code…")
            enabled: bar.win.ready && !bar.win.asking
            onTriggered: bar.win.composeCode(true)
        }
        Platform.MenuSeparator {}
        Platform.MenuItem {
            text: qsTr("Import…")
            enabled: bar.win.ready && !bar.win.asking
            onTriggered: bar.win.chooseImport()
        }
        Platform.MenuItem {
            text: qsTr("Export…")
            enabled: bar.win.ready && !bar.win.asking && bar.win.backend.total > 0
            onTriggered: bar.win.askExport()
        }
        Platform.MenuSeparator {}
        Platform.MenuItem {
            text: qsTr("Between Devices…")
            enabled: bar.win.ready && !bar.win.asking
            onTriggered: bar.win.showDevices()
        }
        Platform.MenuSeparator {}
        Platform.MenuItem {
            text: qsTr("Close Window")
            shortcut: "Ctrl+W"
            onTriggered: bar.win.close()
        }
    }

    Platform.Menu {
        title: qsTr("Edit")

        Platform.MenuItem {
            text: qsTr("Undo")
            shortcut: StandardKey.Undo
            enabled: bar.editor !== null && !bar.editor.readOnly && bar.editor.canUndo
            onTriggered: bar.editor.undo()
        }
        Platform.MenuItem {
            text: qsTr("Redo")
            shortcut: StandardKey.Redo
            enabled: bar.editor !== null && !bar.editor.readOnly && bar.editor.canRedo
            onTriggered: bar.editor.redo()
        }
        Platform.MenuSeparator {}
        Platform.MenuItem {
            text: qsTr("Cut")
            shortcut: StandardKey.Cut
            enabled: bar.editor !== null && !bar.editor.readOnly && bar.editor.selectedText !== ""
            onTriggered: bar.editor.cut()
        }
        Platform.MenuItem {
            text: qsTr("Copy")
            shortcut: StandardKey.Copy
            enabled: bar.editor !== null && bar.editor.selectedText !== ""
            onTriggered: bar.editor.copy()
        }
        Platform.MenuItem {
            text: qsTr("Paste")
            shortcut: StandardKey.Paste
            enabled: bar.editor !== null && !bar.editor.readOnly
            onTriggered: bar.editor.paste()
        }
        Platform.MenuItem {
            text: qsTr("Select All")
            shortcut: StandardKey.SelectAll
            enabled: bar.editor !== null
            onTriggered: bar.editor.selectAll()
        }
        Platform.MenuSeparator {}
        Platform.MenuItem {
            text: bar.win.keys ? qsTr("Find a Passkey") : qsTr("Find a Password")
            shortcut: "Ctrl+F"
            enabled: bar.win.listed && !bar.win.asking
            onTriggered: bar.win.find()
        }
    }

    Platform.Menu {
        title: qsTr("Password")

        Platform.MenuItem {
            text: bar.win.backend.shown !== "" ? qsTr("Hide Password") : qsTr("Show Password")
            enabled: bar.win.passworded
            onTriggered: bar.win.act(() => bar.win.backend.shown !== "" ? bar.win.backend.conceal() : bar.win.backend.reveal())
        }
        Platform.MenuItem {
            text: qsTr("Copy Password")
            shortcut: "Ctrl+Shift+C"
            enabled: bar.win.passworded
            onTriggered: bar.win.act(() => bar.win.backend.copyPassword())
        }
        Platform.MenuItem {
            text: bar.win.backend.codes.shown !== "" ? qsTr("Hide One-Time Code") : qsTr("Show One-Time Code")
            enabled: bar.win.coded
            onTriggered: bar.win.act(() => bar.win.backend.codes.shown !== "" ? bar.win.backend.codes.conceal() : bar.win.backend.codes.reveal())
        }
        Platform.MenuItem {
            text: qsTr("Copy One-Time Code")
            shortcut: "Ctrl+Shift+O"
            enabled: bar.win.coded
            onTriggered: bar.win.act(() => bar.win.backend.codes.copy())
        }
        Platform.MenuItem {
            text: qsTr("Copy User Name")
            enabled: bar.win.chosen && bar.win.backend.entry.user !== ""
            onTriggered: bar.win.act(() => bar.win.backend.copyUser())
        }
        Platform.MenuItem {
            text: qsTr("Open Site")
            enabled: bar.win.chosen && bar.win.backend.entry.kind === "login"
            onTriggered: bar.win.act(() => bar.win.backend.openSite())
        }
        Platform.MenuSeparator {}
        Platform.MenuItem {
            text: qsTr("Edit…")
            enabled: bar.win.chosen && bar.win.backend.entry.kind === "login"
            onTriggered: bar.win.act(() => bar.win.backend.edit())
        }
        Platform.MenuItem {
            text: qsTr("Delete…")
            enabled: bar.win.chosen
            onTriggered: bar.win.askDelete()
        }
        Platform.MenuSeparator {}
        Platform.MenuItem {
            text: qsTr("Check Passwords")
            enabled: bar.win.canCheck && !bar.win.asking
            onTriggered: bar.win.check()
        }
    }
}
