pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// Which keys and clicks answer a panel that opened by itself (AgentRequestPanel, SharePickerPanel): only the person's own, never what was
// meant for another window.
// - Nothing counts until panel.alertArmMs after the panel showed; a key or a click meanwhile starts that time again.
// - Then Tab, the arrows, Return and Space are the panel's. Any other key was typed for another window, whenever it comes: `strayed`, the panel
//   goes back to how it opened, and the time starts again.
// - An answer waits as long after the last key that moved something. A Return or a Space on its heels was typed for another window too.
// Esc is not its matter: it always refuses.
QtObject {
    id: root

    property bool armed: false

    // The panel goes back to how it opened: the focus on what refuses, nothing chosen.
    signal strayed

    readonly property Timer arm: Timer {
        interval: Tokens.panelAlertArmMs
        running: true
        onTriggered: root.armed = true
    }
    readonly property Timer settle: Timer {
        interval: Tokens.panelAlertArmMs
    }

    // Whether nothing counts yet; the time then starts again.
    function early(): bool {
        if (root.armed)
            return false;
        root.arm.restart();
        return true;
    }

    // A key moved the focus or the choice.
    function moved(): void {
        root.settle.restart();
    }

    function stray(): void {
        root.armed = false;
        root.arm.restart();
        root.strayed();
    }

    // Whether an answer that is not a refusal counts now.
    function answers(): bool {
        if (root.early())
            return false;
        if (!root.settle.running)
            return true;
        root.stray();
        return false;
    }

    // A key that no control of the panel took: true when it is not for the panel.
    function refuses(event: var): bool {
        if (root.early())
            return true;
        // A modifier alone is the start of a key.
        if ([Qt.Key_Shift, Qt.Key_Control, Qt.Key_Alt, Qt.Key_AltGr, Qt.Key_Meta, Qt.Key_Super_L, Qt.Key_Super_R, Qt.Key_CapsLock, Qt.Key_NumLock].indexOf(event.key) >= 0)
            return false;
        const own = [Qt.Key_Tab, Qt.Key_Backtab, Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down, Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space];
        if (own.indexOf(event.key) >= 0 && (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) === 0) {
            root.moved();
            return false;
        }
        root.stray();
        return true;
    }
}
