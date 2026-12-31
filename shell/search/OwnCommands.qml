pragma Singleton
import qs.services
import QtQuick
import Quickshell

// The person's commands (commands.json), one store for the session. Search comes and goes (shell.qml destroys it a while after its last use); what runs by itself (ByItself.qml)
// reads them without it (docs/specs/keep.md section 4). Read from the disk when the first of the two asks.
Singleton {
    readonly property CommandStore store: item

    CommandStore {
        id: item
        // The predicate of SessionState.refuses(): locked (confirmed or not); the request path asks it first, this one covers an import in flight.
        locked: SessionState.locked
    }
}
