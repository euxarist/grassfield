pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// Keyboard Shortcuts… > Change…: the keys of one action (ADR-0097, ADR-0079 section 6). They are pressed together in the box, or the keys to
// hold are ticked and the last one is typed alone, which a person who types with one finger can do. The line under them says what the
// choice means: who has these keys now and loses them, or why they cannot be had. Turn Off leaves the action without a shortcut, Put Back
// gives it Grassfield's again (a command of Search has none to put back); the three actions that always keep their keys (R-6.14.11) have neither choice, only one more shortcut.
//
// The box reads keys only while it has the keyboard, like any text field, and nothing else in Grassfield reads a shortcut (R-6.14.12). While
// it records, ten seconds at most however many keys are pressed (Q-76), the session's own shortcuts wait (backend.holdShortcuts, a request the
// compositor honours for the window with the keyboard alone), so that keys already taken arrive here and are refused by name. Then a click
// on the box starts again. Without the compositor's answer they do what they do, and the ticks are the way.
Sheet {
    id: root

    property var backend: null
    property var shortcuts: []
    property var changes: []
    // What each key of the keyboard types, null when it is not known (OwnShortcuts).
    property var signs: null
    property var entry: null
    property string actionTitle: ""
    property var held: []
    // As the file writes it ("K", "code:14"); "" until one is typed.
    property string key: ""
    // The last key pressed is one no shortcut can have.
    property bool unusable: false
    // The keys held in the box now, before the last one ("SUPER").
    property var pressing: []
    // The session's shortcuts wait for this sheet now; whether they did the last time it was asked.
    readonly property bool recording: limit.running
    property bool listens: false
    property alias recordMs: limit.interval
    // The action always keeps its own keys: the ones chosen are added.
    readonly property bool keepsKeys: root.entry !== null && !/^XF86/.test(root.entry.raw) && OwnShortcuts.keeps(root.entry, root.signs)
    // The command of Search it is for (its id), "" for another action.
    readonly property string command: root.entry !== null ? Bindings.commandOf(root.entry.description) : ""
    // The keys chosen, as the file writes them.
    readonly property string raw: root.key !== "" ? OwnShortcuts.join(root.held, root.key) : ""
    readonly property bool allowed: root.raw !== "" && OwnShortcuts.valid(root.raw)
    readonly property var holder: root.allowed && root.entry !== null ? OwnShortcuts.holder(root.shortcuts, root.changes, root.entry, root.raw, root.signs) : {kind: "", description: ""}
    readonly property var current: root.entry !== null ? OwnShortcuts.withChanges(root.shortcuts, root.changes, root.signs).find(e => e.raw === root.entry.raw && e.description === root.entry.description) ?? null : null
    readonly property Form form: root.bodyItem as Form

    // The keys chosen, as the file writes them; "" for none.
    signal chosen(string raw)

    // "Super", or its symbol on an Apple keyboard.
    function modifierName(name: string): string {
        return Appearance.shortcutStyle === "mac" ? MenuShortcut.MODIFIERS.find(m => m.names.indexOf(name.toLowerCase()) >= 0).symbol : qsTranslate("Bindings", Bindings.NAMES[name]);
    }

    function keysText(raw: string): string {
        return MenuShortcut.label(Bindings.translateKeys(OwnShortcuts.words(raw, root.signs), t => qsTranslate("Bindings", t)).split(" + ").join("+"), Appearance.shortcutStyle);
    }

    function actionName(description: string): string {
        return Bindings.actionName(description, t => qsTranslate("Bindings", t));
    }

    readonly property string note: {
        if (root.unusable)
            return qsTr("A shortcut can’t use this key.");
        if (root.key === "")
            return "";
        if (!root.allowed)
            return qsTr("Hold Super, or Ctrl and Alt together: a key alone could not be typed any more, and Ctrl with a letter belongs to the apps.");
        if (root.holder.kind === "fixed")
            return qsTr("%1 is already “%2”, which keeps its keys. Choose others.").arg(root.keysText(root.raw)).arg(root.actionName(root.holder.description));
        if (root.holder.kind === "taken")
            return qsTr("%1 is already “%2”, which will have no shortcut.").arg(root.keysText(root.raw)).arg(root.actionName(root.holder.description));
        if (root.holder.kind === "app")
            return qsTr("%1 is a command of some apps: they will not receive it any more.").arg(root.keysText(root.raw));
        return qsTr("%1 is free.").arg(root.keysText(root.raw));
    }

    title: root.actionTitle
    message: (root.listens ? qsTr("Press the keys together, or tick the keys to hold and type the last key alone.") : qsTr("Tick the keys to hold, then type the last key alone."))
        + (root.keepsKeys ? " " + qsTr("%1 always stays; the keys you choose are added.").arg(root.keysText(root.entry.raw)) : "")
        // Its name is what the program that asked gave; its id is what the keys will run. A kept command's is a number.
        + (root.command === "" ? "" : " " + (root.command.startsWith("kept.") ? qsTr("The keys will run a command you kept.") : qsTr("The keys will run the Search command “%1”.").arg(root.command)))
    confirmText: qsTr("Use This Shortcut")
    confirmEnabled: root.allowed && root.holder.kind !== "fixed" && root.raw !== (root.current?.now ?? "")
    extraButtons: ((root.current?.now ?? "") !== "" && !root.keepsKeys ? [{id: "off", text: qsTr("Turn Off")}] : []).concat(root.current?.changed === true && root.entry.raw !== "" ? [{id: "back", text: qsTr("Put Back")}] : [])

    function openFor(shortcuts: var, changes: var, signs: var, entry: var, title: string): void {
        root.shortcuts = shortcuts;
        root.changes = changes;
        root.signs = signs;
        root.entry = entry;
        root.actionTitle = title;
        const now = OwnShortcuts.split(root.current?.now ?? "");
        // This sheet can open by itself for a command: a letter typed in another window at that moment is not a shortcut.
        root.held = now !== null ? now.held : root.command !== "" ? [] : ["SUPER"];
        root.key = "";
        root.unusable = false;
        root.pressing = [];
        root.open();
        root.form.keyBox.forceActiveFocus();
        root.record();
    }

    // From now, ten seconds at most: the session's shortcuts wait, if the compositor agrees.
    function record(): void {
        if (!root.shown || root.form?.keyBox.activeFocus !== true)
            return;
        root.listens = root.backend !== null && root.backend.holdShortcuts(true);
        if (root.listens)
            limit.restart();
    }

    function letGo(): void {
        root.pressing = [];
        if (!root.recording)
            return;
        limit.stop();
        root.backend.holdShortcuts(false);
    }

    onShownChanged: if (!root.shown)
        root.letGo()
    Component.onDestruction: root.letGo()

    Timer {
        id: limit
        interval: Tokens.settingsChordRecordMs
        onTriggered: {
            root.pressing = [];
            root.backend.holdShortcuts(false);
        }
    }

    // One key press in the box. False for a key that stays the sheet's: Tab, Return once a key is chosen, and Escape are the way out of the
    // box, the default button and Cancel.
    function take(event: var): bool {
        const plain = OwnShortcuts.heldKeys(event.modifiers).filter(m => m !== "SHIFT").length === 0;
        if (plain && (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab || event.key === Qt.Key_Escape || ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && root.key !== "")))
            return false;
        return true;
    }

    function press(event: var): void {
        const now = OwnShortcuts.heldKeys(event.modifiers);
        if (OwnShortcuts.isModifier(event.key)) {
            root.pressing = OwnShortcuts.MODIFIERS.filter(m => now.indexOf(m) >= 0 || OwnShortcuts.modifierOf(event.key) === m);
            return;
        }
        const key = OwnShortcuts.pressedKey(event.key, event.nativeScanCode, root.signs);
        root.pressing = [];
        root.unusable = key === "";
        root.key = key;
        // The keys held with it are the choice; a key typed alone goes with the ticked ones, and with Shift if that is held.
        if (now.some(m => m !== "SHIFT"))
            root.held = now;
        else if (now.length > 0)
            root.hold("SHIFT", true);
    }

    function release(event: var): void {
        const gone = OwnShortcuts.modifierOf(event.key);
        if (root.pressing.length > 0 && gone !== "")
            root.pressing = root.pressing.filter(m => m !== gone);
    }

    // The host writes the choice and may leave an error (`errorText`); the sheet closes when there is none.
    function choose(raw: string): string {
        root.errorText = "";
        root.chosen(raw);
        return root.errorText;
    }

    confirmHandler: () => root.choose(root.raw)
    onExtra: id => {
        // Grassfield's own keys, or none for an action whose own key is a media key.
        if (root.choose(id === "off" || /^XF86/.test(root.entry.raw) ? "" : root.entry.raw) === "")
            root.close();
    }

    function hold(name: string, on: bool): void {
        root.held = OwnShortcuts.MODIFIERS.filter(m => m === name ? on : root.held.indexOf(m) >= 0);
    }

    bodyComponent: Component {
        Form {}
    }

    component Form: Column {
        id: form

        property alias keyBox: keyBox
        // The keys chosen, or the ones held so far.
        readonly property string shownText: root.pressing.length > 0 ? root.pressing.map(m => root.modifierName(m)).join(Appearance.shortcutStyle === "mac" ? "" : "+") + (Appearance.shortcutStyle === "mac" ? "" : "+")
            : root.key !== "" ? root.keysText(root.raw) : ""
        readonly property string hint: root.recording ? qsTr("Press the keys") : root.listens ? qsTr("Click here, then press the keys") : qsTr("Type a key")

        spacing: Tokens.spacingMd

        Row {
            spacing: Tokens.spacingLg

            Repeater {
                model: OwnShortcuts.MODIFIERS

                CheckBox {
                    required property string modelData

                    objectName: "hold" + modelData
                    text: root.modifierName(modelData)
                    checked: root.held.indexOf(modelData) >= 0
                    onToggled: root.hold(modelData, checked)
                }
            }
        }

        // The keys: a field that takes one key press, with the keys held or alone.
        Rectangle {
            id: keyBox
            objectName: "shortcutKey"
            width: parent.width
            height: Tokens.controlFieldHeight
            radius: Tokens.radiusControl
            color: Appearance.withAlpha(Appearance.colors.fill, Appearance.fillOpacity)
            border.width: PixelGrid.stroke(Tokens.controlBorderWidth, PixelGrid.ratio(Window.window, Screen.devicePixelRatio))
            border.color: Appearance.withAlpha(Appearance.colors.materialBorder, Tokens.materialBorderOpacity)
            activeFocusOnTab: true
            Accessible.role: Accessible.HotkeyField
            Accessible.name: qsTr("New shortcut")
            Accessible.description: root.key !== "" ? root.keysText(root.raw) : form.hint
            onActiveFocusChanged: keyBox.activeFocus ? root.record() : root.letGo()

            // The keys are the box's before any shortcut of the window.
            Keys.onShortcutOverride: event => event.accepted = root.take(event)
            Keys.onPressed: event => {
                event.accepted = root.take(event);
                if (event.accepted && !event.isAutoRepeat)
                    root.press(event);
            }
            Keys.onReleased: event => {
                if (!event.isAutoRepeat)
                    root.release(event);
            }

            Text {
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: form.shownText || form.hint
                color: form.shownText !== "" ? Appearance.colors.text : Appearance.windowSecondary
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.typographyBodySize
                font.weight: form.shownText !== "" ? Font.DemiBold : Font.Normal
            }

            TapHandler {
                longPressThreshold: 0
                onTapped: {
                    keyBox.forceActiveFocus();
                    root.record();
                }
            }

            FocusRing {
                shapeRadius: parent.radius
                visible: keyBox.activeFocus
            }
        }

        Text {
            objectName: "shortcutNote"
            width: parent.width
            textFormat: Text.PlainText
            text: root.note
            wrapMode: Text.Wrap
            // Its place is kept: the buttons do not move at each key.
            height: Math.max(implicitHeight, 2 * Tokens.typographyBodyLineHeight)
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyBodyLineHeight
            color: Appearance.windowSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyBodySize
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }
}
