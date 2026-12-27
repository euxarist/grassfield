pragma Singleton
import QtQuick
import Quickshell

// The services whose agent was stopped because it listed or used a tool (search/AskService.qml; docs/specs/ask-services.md section 3): no question goes to
// them until the shell starts again. Kept here because Search goes some seconds after its last use, and what it knew with it.
Singleton {
    id: root

    property var ids: []

    function add(id: string): void {
        if (root.ids.indexOf(id) < 0)
            root.ids = root.ids.concat([id]);
    }
}
