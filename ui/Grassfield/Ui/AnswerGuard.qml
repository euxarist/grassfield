pragma ComponentBehavior: Bound
import QtQuick

// Which keys and clicks answer a panel that opened by itself (an agent's request, the screen-sharing picker, the portal's permission
// alert, Files' questions before a program runs): only the person's own, never what was meant for another window.
// - Nothing counts until panel.alertArmMs after the panel showed; a key or a click meanwhile starts that time again.
// - Then Tab, the arrows, Return and Space are the panel's. Any other key was typed for another window, whenever it comes: `strayed`, the panel
//   goes back to how it opened, and the time starts again.
// - An answer waits as long after the last key that moved something. A Return or a Space on its heels was typed for another window too.
// Esc is not its matter: it always refuses.
QtObject {
    id: root

    property int armMs: Tokens.panelAlertArmMs
    // The panel is there to be answered. One that is not on screen from the start gives false, then start() and stop().
    property bool active: true
    property bool armed: false

    // The panel goes back to how it opened: the focus on what refuses, or on nothing that answers; nothing chosen.
    signal strayed

    readonly property Timer arm: Timer {
        interval: root.armMs
        onTriggered: root.armed = root.active
    }
    readonly property Timer settle: Timer {
        interval: root.armMs
    }

    Component.onCompleted: {
        if (root.active)
            root.start();
    }

    // The panel shows (again): the time starts.
    function start(): void {
        root.active = true;
        root.armed = false;
        root.settle.stop();
        root.arm.restart();
    }

    // The panel is gone, or another window is in front of it: nothing answers it.
    function stop(): void {
        root.active = false;
        root.armed = false;
        root.arm.stop();
    }

    // Whether nothing counts yet; the time then starts again.
    function early(): bool {
        if (root.armed)
            return false;
        if (root.active)
            root.arm.restart();
        return true;
    }

    // A key moved the focus or the choice.
    function moved(): void {
        root.settle.restart();
    }

    // `control` may have the keyboard now: moved, when a key gave it. (A control takes Tab before the panel sees it.)
    function reached(control: var): void {
        if (control && control.activeFocus && (control.focusReason === Qt.TabFocusReason || control.focusReason === Qt.BacktabFocusReason))
            root.moved();
    }

    function stray(): void {
        root.armed = false;
        if (root.active)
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

    // Whether a choice, which answers nothing by itself, counts now. One that comes too early is not taken, and that is all: the other choices and the
    // focus stay as they are.
    function chooses(): bool {
        if (root.early())
            return false;
        if (!root.settle.running)
            return true;
        root.moved();
        return false;
    }

    // A key that no control of the panel took: true when it is not for the panel.
    function refuses(event: var): bool {
        if (event.key === Qt.Key_Escape)
            return false;
        if (root.early())
            return true;
        // A modifier alone is the start of a key. So is Insert, the key that a screen reader's commands start with; with another one it copies or
        // pastes.
        const none = (event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) === 0;
        if ((event.key === Qt.Key_Insert && none) || [Qt.Key_Shift, Qt.Key_Control, Qt.Key_Alt, Qt.Key_AltGr, Qt.Key_Meta, Qt.Key_Super_L, Qt.Key_Super_R, Qt.Key_CapsLock, Qt.Key_NumLock].indexOf(event.key) >= 0)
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
