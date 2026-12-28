import QtQuick

// Tells Search when the first files of a typed query are on the screen (P4: "search keystroke->files", docs/specs/search.md). It listens
// to the window only while files are waiting to be shown, and asks for no frame of its own.
Item {
    id: root

    required property var controller
    // The window that shows the results; null while it is closed.
    property var window: null
    // The keystroke whose files the last frame was prepared with.
    property real preparedKeyMs: 0

    visible: false

    Connections {
        target: root.window !== null && root.controller.filesListed !== "" ? root.window : null

        // The frame that is on its way to the screen when the files arrive does not hold them; the next one that is prepared does.
        function onAfterSynchronizing(): void {
            root.preparedKeyMs = root.controller.filesKeyMs;
        }

        function onFrameSwapped(): void {
            if (root.controller.filesListed !== "" && root.preparedKeyMs === root.controller.filesKeyMs)
                root.controller.filesShown();
        }
    }
}
