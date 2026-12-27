import QtQuick
import Grassfield.Ui

// The keys of the session's shortcuts, for the pages that name them in a text: Grassfield's own, or the person's (Keyboard > Keyboard
// Shortcuts…, ADR-0097), as shell/platform/SessionConfig.qml writes them in the menus. A page has one and follows the file from then on.
QtObject {
    id: root

    required property var backend

    readonly property string path: root.backend ? root.backend.configFile.replace(/[^/]*$/, "shortcuts.lua") : ""
    property var changes: []

    // What to write for the action whose first keys are `was`, `own` in words ("Super+Ctrl+X"); "" once the person switched it off.
    function keys(action: string, was: string, own: string): string {
        const now = OwnShortcuts.menuKeys(root.changes, action, was);
        return MenuShortcut.label(now === null ? own : Bindings.translateKeys(now, t => qsTranslate("Bindings", t)).split(" + ").join("+"), Appearance.shortcutStyle);
    }

    function reload(): void {
        const file = root.backend.readText(root.path);
        root.changes = file.ok ? OwnShortcuts.parse(file.text) : [];
    }

    Component.onCompleted: {
        root.reload();
        if (typeof root.backend.watch === "function")
            root.backend.watch(root.path);
    }

    readonly property Connections ownFile: Connections {
        target: root.backend
        ignoreUnknownSignals: true

        function onFileChanged(path: string): void {
            if (path === root.path)
                root.reload();
        }
    }
}
