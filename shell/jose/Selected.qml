import QtQuick
import Quickshell
import Quickshell.Io
import "../search/TextCommands.js" as Copied

// The text selected in the app in front (ADR-0113 D-6; docs/specs/jose.md section 6), read once when José opens by his key and never otherwise. It stays in memory. A selection that was there
// the last time is not new: it is offered, and does not go along by itself.
Scope {
    id: root

    signal came(text: string, isNew: bool)
    // There is one, and it is not taken: "long", or "secret" (marked as a password).
    signal missed(why: string)

    // The selection of the last reading.
    property string seen: ""

    function read(): void {
        reader.running = false;
        reader.running = true;
    }

    function drop(): void {
        reader.running = false;
    }

    Process {
        id: reader
        command: ["sh", Quickshell.shellPath("search/copied-text.sh"), "--primary"]
        stdout: StdioCollector {
            id: out
        }
        onExited: exitCode => {
            const c = Copied.copied(exitCode, out.text);
            if (c.why !== "") {
                if (c.why === "long" || c.why === "secret")
                    root.missed(c.why);
                return;
            }
            const isNew = c.text !== root.seen;
            root.seen = c.text;
            root.came(c.text, isNew);
        }
    }
}
