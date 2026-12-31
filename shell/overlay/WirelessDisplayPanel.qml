pragma ComponentBehavior: Bound
import qs.services
import QtQuick
import QtQuick.Window
import Grassfield.Ui
import "../services/WirelessDisplayLogic.js" as Logic

// Wireless Display (docs/specs/wireless-display.md; ADR-0118; cahier R-6.23.x): the televisions and receivers of the network, and what this
// computer shows on the one chosen, one more display or the same picture. While one connects or is connected the panel says so and ends it.
// WirelessDisplay does the work; the search lasts as long as this panel. Keys: Up and Down choose a receiver, Return connects, Esc closes
// (a connection goes on, in the menu bar). A receiver's name comes from the network: plain text, bounded there.
Dialog {
    id: root

    readonly property string phase: WirelessDisplay.phase
    readonly property var receivers: WirelessDisplay.receivers
    // What the panel shows: "absent" (the program is not installed), "choose", "wait", "code", "on".
    readonly property string view: phase === "on" ? "on" : phase === "pairing" ? "code" : phase !== "" ? "wait" : !WirelessDisplay.looked ? "" : WirelessDisplay.installed ? "choose" : "absent"
    // The receiver the keys are on, by its id: a list that changes under them never changes what is chosen.
    property string chosen: ""
    property int place: 0
    // The receiver tried last, chosen again as soon as it is found again, until the person chooses.
    property string tried: ""
    readonly property int current: root.receivers.findIndex(r => r.id === root.chosen)
    property string mode: "extend"
    readonly property var failure: root.view === "choose" ? WirelessDisplay.failure : null
    // The program ended by itself: nothing searches any more.
    readonly property bool stopped: root.failure !== null && WirelessDisplay.broken

    title: qsTr("Wireless Display")
    message: {
        switch (root.view) {
        case "absent":
            return WirelessDisplay.castPart === "offered" ? qsTr("Showing this computer’s picture on a television needs one more piece of software. Settings installs it.")
                : qsTr("Showing this computer’s picture on a television needs one more piece of software, cast-helper. It cannot be installed from here yet.");
        case "choose":
            return qsTr("Choose where to show this computer’s picture. It arrives a moment late: right for a film or slides, not for a game.");
        case "code":
            return WirelessDisplay.credential === "password" ? qsTr("Type the password of “%1”.").arg(WirelessDisplay.name) : qsTr("Type the code shown on “%1”.").arg(WirelessDisplay.name);
        case "on":
            return (WirelessDisplay.mode === "extend" ? qsTr("“%1” is one more display, at the right of the others.") : qsTr("“%1” shows the same picture as this display.")).arg(WirelessDisplay.name)
                + " " + root.soundWords(WirelessDisplay.sound);
        }
        return "";
    }
    sheet: true
    panelWidth: Tokens.panelWirelessDisplayWidth

    // Settings can install what is missing: a package repository of this computer has it.
    readonly property bool settingsHelps: root.view === "absent" ? WirelessDisplay.castPart === "offered"
        : root.failure !== null && root.failure.reason === "missing" && root.failure.missing.indexOf("doubletake") >= 0 && WirelessDisplay.airplayPart === "offered"

    // Where the sound goes: all of it, for the engine takes what the computer plays, not what one app does.
    function soundWords(where: string): string {
        return where === "here" ? qsTr("The sound stays on this computer.")
            : where === "both" ? qsTr("All the sound of this computer is heard there too, calls included.")
            : qsTr("All the sound of this computer goes there, calls included.");
    }

    // Why the last try did not work, and what to do about it.
    readonly property string reason: {
        if (root.failure === null)
            return "";
        const name = root.failure.name;
        switch (root.failure.reason) {
        case "missing":
            return root.failure.missing.length === 0 ? qsTr("This computer cannot prepare the picture for “%1”.").arg(name)
                : root.settingsHelps ? qsTr("“%1” needs one more piece of software. Settings installs it.").arg(name)
                : qsTr("“%1” needs software that is not on this computer: %2.").arg(name).arg(root.failure.missing.join(", "));
        case "refused":
            return qsTr("“%1” did not take the picture. Turn it off and on, then try again.").arg(name)
                + (root.failure.airplay ? " " + qsTr("If this computer’s firewall is on, open the UDP ports %1 to your local network.").arg(Logic.AIRPLAY_PORTS) : "");
        case "lost":
            return qsTr("“%1” does not answer any more. Is it on, and on the same network?").arg(name);
        case "ended":
            return qsTr("“%1” ended the connection.").arg(name);
        case "share":
            return qsTr("Nothing is shown on “%1”: the screen was not shared.").arg(name);
        case "output":
            return qsTr("One more display could not be made for “%1”. Mirror may still work.").arg(name);
        case "busy":
        case "unanswered":
            return qsTr("“%1” took too long to answer. Try again.").arg(name);
        case "stopped":
            return qsTr("The program that speaks to the televisions stopped.");
        }
        return qsTr("“%1” could not be connected.").arg(name);
    }

    // What a receiver is, then Google Cast when it speaks it (a name, never translated), then what tells it from another one that says the same. The
    // other way is not named.
    function detail(receiver: var): string {
        const words = [receiver.model !== receiver.name ? receiver.model : "", receiver.cast ? "Google Cast" : "", receiver.mark !== "" ? qsTr("ends in %1", "the end of a television's own number").arg(receiver.mark) : ""];
        return words.filter(w => w !== "").join(" · ");
    }

    function connectNow(): void {
        if (root.view === "choose" && root.current >= 0 && WirelessDisplay.connectTo(root.chosen, root.mode))
            root.tried = root.chosen;
    }

    function giveCode(): void {
        if (WirelessDisplay.pair(code.text))
            code.clear();
    }

    function openSettings(): void {
        SettingsApp.openSection("displays#wireless", "");
        Popups.close();
    }

    function go(step: int): void {
        const next = Math.max(0, Math.min(root.receivers.length - 1, root.current + step));
        if (root.receivers.length === 0)
            return;
        root.chosen = root.receivers[next].id;
        root.place = next;
        root.tried = "";
        list.positionViewAtIndex(next, ListView.Contain);
    }

    onReceiversChanged: {
        const again = root.receivers.some(r => r.id === root.tried);
        const at = Logic.rowOf(root.receivers, again ? root.tried : root.chosen, root.place);
        root.chosen = at >= 0 ? root.receivers[at].id : "";
        root.place = Math.max(at, 0);
    }

    // The keyboard goes with what the panel shows.
    function placeFocus(): void {
        if (root.view === "choose")
            list.forceActiveFocus();
        else if (root.view === "code")
            code.forceActiveFocus();
        else
            closeButton.forceActiveFocus();
    }

    onViewChanged: Qt.callLater(root.placeFocus)
    Component.onCompleted: {
        root.mode = WirelessDisplay.mode;
        root.tried = WirelessDisplay.failure?.id ?? "";
        Qt.callLater(root.placeFocus);
    }

    onRejected: Popups.close()

    FontMetrics {
        id: nameMetrics
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyMenuSize
    }
    FontMetrics {
        id: noteMetrics
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyCaptionSize
    }
    readonly property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    readonly property real rowHeight: PixelGrid.snapUp(Math.max(Tokens.menuItemHeight, nameMetrics.lineSpacing + noteMetrics.lineSpacing + 2 * Tokens.spacingXs), root.pixelRatio)

    component Words: Text {
        width: parent ? parent.width : 0
        visible: text !== ""
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Appearance.colors.textSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyBodySize
        lineHeight: Tokens.typographyBodyLineHeight
        lineHeightMode: Text.FixedHeight
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }

    content: [
        Words {
            objectName: "reason"
            text: root.reason
            color: Appearance.colors.text
            Accessible.role: Accessible.AlertMessage
        },
        Rectangle {
            visible: root.view === "choose" && !root.stopped
            width: parent.width
            height: visible ? Math.max(Tokens.panelWirelessDisplayRowsMin, Math.min(root.receivers.length, Tokens.panelWirelessDisplayRows)) * root.rowHeight + 2 * Tokens.spacingXs : 0
            radius: Tokens.radiusControl
            color: Appearance.dark ? Appearance.withAlpha(Appearance.colors.fill, Tokens.materialFillOpacity / 2) : Appearance.lightWellFill
            // One device pixel at every scale, as Stop an App's well.
            border.width: PixelGrid.hairline(root.pixelRatio)
            border.color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)

            KeyFocus {
                id: listFocus
                target: list
                pointer: Popups.openedByPointer
            }

            FocusRing {
                visible: listFocus.active
            }

            Column {
                visible: root.receivers.length === 0
                anchors.centerIn: parent
                width: parent.width - 2 * Tokens.spacingLg
                spacing: Tokens.spacingSm

                Spinner {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: !WirelessDisplay.searchFailed
                    running: visible
                    Accessible.ignored: true
                }

                Words {
                    objectName: "looking"
                    horizontalAlignment: Text.AlignHCenter
                    text: WirelessDisplay.searchFailed ? qsTr("The network cannot be searched: the service that finds its devices (Avahi) does not answer.")
                        : qsTr("Looking for televisions. Turn yours on, on the same network as this computer.")
                }
            }

            ListView {
                id: list
                objectName: "receiverList"
                boundsBehavior: Flickable.StopAtBounds
                anchors.fill: parent
                anchors.margins: Tokens.spacingXs
                clip: true
                activeFocusOnTab: true
                currentIndex: root.current
                highlightFollowsCurrentItem: false
                model: root.receivers.length
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Televisions and receivers")

                Keys.onUpPressed: root.go(-1)
                Keys.onDownPressed: root.go(1)
                Keys.onReturnPressed: root.connectNow()
                Keys.onEnterPressed: root.connectNow()

                delegate: ReceiverRow {}
            }

            ScrollBar {
                flickable: list
            }
        },
        Column {
            visible: root.view === "choose" && !root.stopped
            width: parent.width
            spacing: Tokens.spacingXs

            SegmentedControl {
                objectName: "modePicker"
                width: parent.width
                fill: true
                accessibleName: qsTr("What it shows")
                model: [
                    {
                        id: "extend",
                        text: qsTr("Extend")
                    },
                    {
                        id: "mirror",
                        text: qsTr("Mirror")
                    }
                ]
                value: root.mode
                onPicked: id => root.mode = id
            }

            Words {
                objectName: "modeText"
                text: root.mode === "extend" ? qsTr("One more display, with its own desktops and windows.") : qsTr("The same picture as this display.")
                font.pixelSize: Tokens.typographyCaptionSize
            }

            Words {
                objectName: "soundText"
                visible: root.current >= 0
                text: root.current >= 0 ? root.soundWords(root.receivers[root.current].cast ? "there" : "here") : ""
                font.pixelSize: Tokens.typographyCaptionSize
            }
        },
        Row {
            visible: root.view === "wait"
            spacing: Tokens.spacingSm

            Spinner {
                id: waiting
                running: visible
                anchors.verticalCenter: parent.verticalCenter
                Accessible.ignored: true
            }

            Words {
                objectName: "waiting"
                anchors.verticalCenter: parent.verticalCenter
                width: root.width - 2 * root.pad - waiting.width - parent.spacing
                color: Appearance.colors.text
                text: (root.phase === "ending" ? qsTr("Disconnecting from “%1”…") : qsTr("Connecting to “%1”…")).arg(WirelessDisplay.name)
            }
        },
        Column {
            visible: root.view === "code"
            width: parent.width
            spacing: Tokens.spacingXs

            TextField {
                id: code
                objectName: "code"
                width: parent.width
                maximumLength: 64
                accessibleName: WirelessDisplay.credential === "password" ? qsTr("Password") : qsTr("Code")
                echoMode: WirelessDisplay.credential === "password" ? TextInput.Password : TextInput.Normal
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                onAccepted: root.giveCode()
            }

            Words {
                visible: WirelessDisplay.codeRefused
                color: Appearance.colors.text
                text: qsTr("That was not it. Try again.")
                Accessible.role: Accessible.AlertMessage
            }
        }
    ]

    component ReceiverRow: Item {
        id: row

        required property int index
        readonly property var info: root.receivers[row.index] ?? null
        readonly property bool current: row.info !== null && row.info.id === root.chosen
        readonly property string name: row.info ? row.info.name || qsTr("Unnamed receiver") : ""
        readonly property string note: row.info ? root.detail(row.info) : ""

        function choose(): void {
            if (row.info === null)
                return;
            root.chosen = row.info.id;
            root.place = row.index;
            root.tried = "";
        }

        width: ListView.view ? ListView.view.width : 0
        height: root.rowHeight
        Accessible.role: Accessible.ListItem
        Accessible.name: row.note !== "" ? row.name + ", " + row.note : row.name
        Accessible.selectable: true
        Accessible.selected: row.current
        Accessible.focusable: true
        Accessible.onPressAction: row.choose()

        // The chosen row: the selection's fill, concentric with the well, as in Stop an App.
        Rectangle {
            anchors.fill: parent
            visible: row.current
            radius: Tokens.radiusControl - Tokens.spacingXs
            color: Appearance.colors.selection
        }

        Icon {
            id: glyph
            anchors.verticalCenter: parent.verticalCenter
            x: Tokens.spacingSm
            size: Tokens.menuIconSize
            name: "display"
            color: row.current ? Appearance.colors.selectionText : Appearance.colors.text
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: glyph.right
            anchors.leftMargin: Tokens.spacingSm
            anchors.right: parent.right
            anchors.rightMargin: Tokens.spacingSm

            ElidedText {
                width: parent.width
                text: row.name
                textFormat: Text.PlainText
                color: row.current ? Appearance.colors.selectionText : Appearance.colors.text
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.typographyMenuSize
            }

            ElidedText {
                width: parent.width
                visible: row.note !== ""
                text: row.note
                textFormat: Text.PlainText
                color: row.current ? Appearance.colors.selectionText : Appearance.colors.textSecondary
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.typographyCaptionSize
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: {
                row.choose();
                list.forceActiveFocus();
            }
            onDoubleClicked: root.connectNow()
        }
    }

    buttons: [
        Button {
            id: closeButton
            text: root.view === "choose" ? qsTr("Cancel") : qsTr("Close")
            onClicked: Popups.close()
        },
        // Two, for the row measures its buttons as one comes or goes.
        Button {
            visible: WirelessDisplay.busy && root.phase !== "ending" && root.view !== "on"
            text: qsTr("Stop", "ends a connection being made")
            onClicked: WirelessDisplay.disconnectNow()
        },
        Button {
            visible: root.view === "on"
            text: qsTr("Disconnect")
            onClicked: WirelessDisplay.disconnectNow()
        },
        Button {
            visible: root.settingsHelps
            text: qsTr("Open Settings…")
            primary: root.view === "absent"
            onClicked: root.openSettings()
        },
        Button {
            visible: root.stopped || (root.view === "choose" && WirelessDisplay.searchFailed && root.receivers.length === 0)
            text: qsTr("Try Again")
            primary: true
            onClicked: WirelessDisplay.retry()
        },
        Button {
            visible: root.view === "choose" && !root.stopped && root.receivers.length > 0
            text: qsTr("Connect")
            primary: true
            enabled: root.current >= 0 && WirelessDisplay.ready
            onClicked: root.connectNow()
        },
        Button {
            visible: root.view === "code"
            text: qsTr("Connect", "gives the code")
            primary: true
            enabled: Logic.isCode(code.text)
            onClicked: root.giveCode()
        }
    ]
}
