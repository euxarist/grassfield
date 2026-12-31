pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// Grassfield Phone (docs/specs/phone.md; ADR-0112, Q-171): a number typed with the keys or the keyboard, or a contact's name, and the phone
// connected with Grassfield Connect calls it. The call itself is in the menu bar, as every call. When nobody can be called, the window says why and
// what to do.
Window {
    id: root

    // Set by the launcher (src/main.cpp).
    required property var backend
    // The registrar is there (kept up to date by src/main.cpp): the window exports its menus to the global menu bar.
    required property bool globalMenu
    // ADR-0015: this window draws its own chrome.
    property string gfChromeRole: "phone"

    readonly property bool ready: root.backend.state === "ready"
    readonly property alias field: number
    // The contact chosen, {name, number, phone, phoneName}; null while a number or a name is typed.
    property var to: null
    // The number that Call calls, "" when there is none yet.
    readonly property string callee: root.to !== null ? root.to.number : root.backend.callable(number.text)
    // A name is typed: the people it finds take the place of the keys.
    readonly property bool named: root.to === null && !root.backend.isDigits(number.text)
    // The contact whose number is typed.
    readonly property var known: {
        if (root.to !== null || root.named || root.callee === "")
            return null;
        return root.backend.people.find(p => root.backend.sameNumber(p.number, root.callee)) ?? null;
    }
    // One sentence under Call; `wrong` when it is a failure.
    property string notice: ""
    property bool wrong: false
    readonly property real pixelRatio: PixelGrid.ratio(root, Screen.devicePixelRatio)

    title: qsTr("Phone")
    width: Tokens.phoneWindowWidth
    height: Tokens.phoneWindowHeight
    minimumWidth: Tokens.phoneWindowWidth
    minimumHeight: Tokens.phoneWindowHeight
    visible: true
    color: Appearance.colors.windowBackground

    // A second launch (src/main.cpp).
    function activate(): void {
        root.show();
        root.raise();
        root.requestActivate();
    }

    function say(sentence: string, wrong: bool): void {
        root.notice = sentence;
        root.wrong = wrong;
    }

    // What the field holds was changed by the person: with the keyboard, a key, or a paste.
    function typed(): void {
        root.to = null;
        root.say("", false);
        root.backend.words = number.text;
        people.currentIndex = 0;
    }

    function press(key: string): void {
        if (root.to !== null)
            number.clear();
        else if (number.selectedText !== "")
            number.remove(number.selectionStart, number.selectionEnd);
        number.insert(number.cursorPosition, key);
        root.typed();
    }

    function erase(): void {
        if (root.to !== null)
            number.clear();
        else if (number.selectedText !== "")
            number.remove(number.selectionStart, number.selectionEnd);
        else if (number.cursorPosition > 0)
            number.remove(number.cursorPosition - 1, number.cursorPosition);
        root.typed();
    }

    // A contact with several phones here is called by the one that has the number.
    function choose(person: var): void {
        root.typed();
        root.backend.phone = person.phone;
        root.to = person;
        number.text = person.name;
        number.forceActiveFocus();
        number.selectAll();
    }

    function call(): void {
        if (root.ready && root.callee !== "" && !root.backend.placing) {
            root.say("", false);
            root.backend.place(root.callee);
        }
    }

    Theme {
        backend: root.backend
    }

    Loader {
        active: root.globalMenu
        sourceComponent: GlobalMenu {
            win: root
        }
    }

    Connections {
        target: root.backend
        function onPlaced(done: bool): void {
            root.say(done ? qsTr("The call is in the menu bar.") : qsTr("The call could not be placed."), !done);
        }
        function onFailed(message: string): void {
            root.say(message, true);
        }
    }

    // The key of the window, while the global menu is not there to hold it.
    Shortcut {
        sequence: "Ctrl+W"
        onActivated: root.close()
        onActivatedAmbiguously: root.close()
    }

    UnifiedToolbar {
        id: toolbar
        width: parent.width
        window: root
        title: root.title
        canMinimize: root.backend.canMinimize
        doubleClickAction: root.backend.titlebarDoubleClick
    }

    Column {
        id: pad
        visible: root.ready
        anchors.horizontalCenter: parent.horizontalCenter
        y: toolbar.height + Tokens.spacingSm
        width: Tokens.phoneWindowWidth - 2 * Tokens.spacingXl
        spacing: Tokens.spacingMd

        // Which phone calls, when several can.
        ComboBox {
            objectName: "phones"
            visible: root.backend.phones.length > 1
            width: parent.width
            accessibleName: qsTr("Call with")
            model: root.backend.phones.map(p => ({id: p.id, text: p.name}))
            value: root.backend.phone
            onPicked: id => root.backend.phone = id
        }

        Column {
            width: parent.width
            spacing: Tokens.spacingXs

            TextField {
                id: number
                objectName: "number"
                width: parent.width
                height: PixelGrid.snap(Tokens.phoneKeyHeight, root.pixelRatio)
                focus: true
                horizontalAlignment: TextInput.AlignHCenter
                font.pixelSize: Tokens.phoneNumberSize
                font.family: Appearance.fontFamily
                font.variableAxes: Appearance.axes(Tokens.phoneNumberSize)
                accessibleName: qsTr("Name or number")
                onTextEdited: root.typed()
                Keys.onDownPressed: people.currentIndex = Math.min(people.count - 1, people.currentIndex + 1)
                Keys.onUpPressed: people.currentIndex = Math.max(0, people.currentIndex - 1)
                onAccepted: {
                    if (root.named) {
                        if (people.count > 0)
                            root.choose(root.backend.people[people.currentIndex]);
                    } else {
                        root.call();
                    }
                }
            }

            // What to type, whose the number is, or the number of the one chosen. A place for it from the start: the keys do not move. (A centred
            // field shows no hint of its own while it has the keyboard.)
            ElidedText {
                objectName: "whose"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: number.length === 0 ? qsTr("Name or number") : root.to !== null ? root.to.number : root.known !== null ? root.known.name : " "
                textFormat: Text.PlainText
                maximumLineCount: 1
                color: Appearance.windowSecondary
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.typographyBodySize
                font.weight: Tokens.typographyMenuWeight
                Accessible.ignored: number.length === 0 || text === " "
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }

        Item {
            width: parent.width
            height: keys.implicitHeight

            Grid {
                id: keys
                objectName: "keys"
                visible: !root.named
                width: parent.width
                columns: 3
                spacing: Tokens.spacingSm

                Repeater {
                    model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "+", "0", "delete"]

                    delegate: Button {
                        id: key
                        required property string modelData
                        readonly property bool erases: key.modelData === "delete"

                        objectName: "key" + key.modelData
                        width: PixelGrid.snap((keys.width - 2 * keys.spacing) / 3, root.pixelRatio)
                        height: PixelGrid.snap(Tokens.phoneKeyHeight, root.pixelRatio)
                        // The field keeps the keyboard, whatever is clicked, and Call too.
                        focusPolicy: Qt.TabFocus
                        autoRepeat: key.erases
                        capsule: true
                        enabled: !key.erases || number.length > 0
                        Accessible.name: key.erases ? qsTr("Delete") : key.modelData === "+" ? qsTr("Plus") : key.modelData
                        onClicked: key.erases ? root.erase() : root.press(key.modelData)

                        Text {
                            anchors.centerIn: parent
                            visible: !key.erases
                            text: key.modelData
                            textFormat: Text.PlainText
                            color: key.labelColor
                            font.family: Appearance.fontFamily
                            font.pixelSize: Tokens.phoneNumberSize
                            font.variableAxes: Appearance.axes(Tokens.phoneNumberSize)
                            Accessible.ignored: true
                        }
                        Icon {
                            anchors.centerIn: parent
                            visible: key.erases
                            name: "delete-left"
                            size: Tokens.controlToolIconSize
                            color: key.labelColor
                        }
                    }
                }
            }

            // The contacts that match the name typed.
            ListView {
                id: people
                objectName: "people"
                anchors.fill: parent
                visible: root.named && count > 0
                clip: true
                interactive: false
                currentIndex: 0
                model: root.named ? root.backend.people : []
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Contacts")

                delegate: PersonRow {
                    width: ListView.view.width
                    selected: index === people.currentIndex
                    // Which phone calls, when several can.
                    several: root.backend.phones.length > 1
                    onChosen: root.choose(modelData)
                }
            }

            StateMessage {
                objectName: "nobody"
                anchors.fill: parent
                visible: root.named && people.count === 0 && !root.backend.looking
                glyph: "search"
                text: root.backend.names ? qsTr("No contact found") : qsTr("“%1” doesn’t give its contacts").arg(DisplayName.text(root.backend.phoneName))
                detail: root.backend.names ? "" : qsTr("Allow contacts for this computer in its Bluetooth settings, or type the number.")
            }
        }

        Button {
            objectName: "call"
            width: parent.width
            height: PixelGrid.snap(Tokens.phoneKeyHeight, root.pixelRatio)
            primary: true
            capsule: true
            focusPolicy: Qt.TabFocus
            enabled: root.callee !== "" && !root.backend.placing
            text: root.backend.placing ? qsTr("Calling…") : qsTr("Call", "a verb: calls the number typed")
            onClicked: root.call()
        }

        Text {
            objectName: "notice"
            width: parent.width
            visible: text !== ""
            text: root.notice !== "" ? root.notice : /[*#]/.test(number.text) && root.to === null ? qsTr("Codes with * or # are typed on the phone.") : ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyCaptionLineHeight
            color: root.wrong ? Appearance.colors.danger : Appearance.windowSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
            font.weight: Tokens.typographySmallWeight
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
    }

    // Why nobody can be called, and what to do (cahier des charges R-6.16.6).
    StateMessage {
        objectName: "phoneState"
        anchors.fill: parent
        visible: !root.ready
        busy: root.backend.state === "opening"
        glyph: "handset"
        text: {
            const name = DisplayName.text(root.backend.phoneName);
            switch (root.backend.state) {
            case "off":
                return qsTr("Connect is off");
            case "none":
                return qsTr("No phone is connected");
            case "refused":
                return qsTr("The calls of “%1” are off here").arg(name);
            case "away":
                return qsTr("“%1” isn’t here").arg(name);
            case "closed":
                return qsTr("The calls of “%1” don’t come here").arg(name);
            case "opening":
                return qsTr("Connecting to “%1”…").arg(name);
            }
            return "";
        }
        detail: {
            switch (root.backend.state) {
            case "off":
                return qsTr("Connect lets your phone call from this computer.");
            case "none":
                return qsTr("Pair your phone with this computer to call from here.");
            case "refused":
                return qsTr("Turn them on in Settings to call with it from here.");
            case "away":
                return qsTr("Bring it near this computer, with its Bluetooth on.");
            case "closed":
                return qsTr("In Settings, turn its calls off and on again to ask for them.");
            }
            return "";
        }
        actionText: root.backend.state === "none" ? qsTr("Bluetooth Settings…") : ["off", "refused", "closed"].includes(root.backend.state) ? qsTr("Connect Settings…") : ""
        onActionTriggered: root.backend.openSettings(root.backend.state === "none" ? "bluetooth" : "connect")
    }
}
