pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// The password chosen: its site, its user name, the password (hidden until the person confirmed that it is them), when it was changed, and what is
// to be said of it. The password itself is a plain text that cannot be selected: it leaves by the Copy button only, marked and for a minute.
Flickable {
    id: root

    // Main.qml.
    required property var win
    readonly property var backend: root.win.backend
    readonly property var entry: root.backend.entry
    readonly property bool login: root.entry.kind === "login"
    readonly property bool shown: root.backend.shown !== ""

    contentHeight: column.height + 2 * Tokens.spacingLg
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    Column {
        id: column
        x: Tokens.spacingLg
        y: Tokens.spacingLg
        width: Math.min(root.width - 2 * x, Tokens.passwordsDetailMaxWidth)
        spacing: Tokens.spacingLg

        Text {
            objectName: "detailTitle"
            width: parent.width
            text: root.entry.title ?? ""
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 3
            elide: Text.ElideRight
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyTitleLineHeight
            color: Appearance.colors.text
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyTitleSize
            font.weight: Tokens.typographyTitleWeight
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }

        Column {
            objectName: "warnings"
            visible: root.entry.easy === true || root.entry.uses > 1
            width: parent.width
            spacing: Tokens.spacingXs

            Repeater {
                model: [root.entry.uses > 1 ? qsTr("Used for %n sites: whoever learns it on one can open the others.", "", root.entry.uses) : "",
                    root.entry.easy === true ? qsTr("Easy to guess: change it on the site, then here.") : ""].filter(text => text !== "")

                Item {
                    id: warning
                    required property string modelData
                    width: column.width
                    height: Math.max(sign.height, words.implicitHeight)

                    Icon {
                        id: sign
                        name: "exclamationmark-triangle"
                        size: Tokens.menuIconSize
                        color: Appearance.colors.text
                    }
                    Text {
                        id: words
                        x: sign.width + Tokens.spacingSm
                        width: parent.width - x
                        text: warning.modelData
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        lineHeightMode: Text.FixedHeight
                        lineHeight: Tokens.typographyBodyLineHeight
                        color: Appearance.colors.text
                        font.family: Appearance.fontFamily
                        font.pixelSize: Tokens.typographyBodySize
                    }
                }
            }
        }

        Rectangle {
            width: parent.width
            height: facts.height
            radius: Tokens.radiusGroup
            color: Appearance.colors.groupFill
            border.width: Appearance.increaseContrast ? Tokens.controlBorderWidth : 0
            border.color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)

            Column {
                id: facts
                width: parent.width

                Fact {
                    label: root.login ? qsTr("Site") : qsTr("Network place")
                    value: root.entry.site ?? ""

                    Button {
                        objectName: "openSite"
                        visible: root.login
                        push: true
                        text: qsTr("Open")
                        Accessible.name: qsTr("Open the site")
                        onClicked: root.win.act(() => root.backend.openSite())
                    }
                }
                Fact {
                    label: qsTr("User name")
                    value: root.entry.user !== "" ? (root.entry.user ?? "") : qsTr("None")

                    Button {
                        objectName: "copyUser"
                        visible: root.entry.user !== ""
                        push: true
                        text: qsTr("Copy")
                        Accessible.name: qsTr("Copy the user name")
                        onClicked: root.win.act(() => root.backend.copyUser())
                    }
                }
                Fact {
                    objectName: "password"
                    label: qsTr("Password")
                    // As many dots for every password: the length is not to be read before the confirmation.
                    value: root.shown ? root.backend.shown : "●●●●●●●●"
                    spoken: root.shown ? root.backend.shown : qsTr("hidden")
                    last: changed.value === "" && !profile.visible

                    Button {
                        objectName: "show"
                        push: true
                        enabled: !root.backend.waiting
                        text: root.shown ? qsTr("Hide") : qsTr("Show")
                        Accessible.name: root.shown ? qsTr("Hide the password") : qsTr("Show the password")
                        onClicked: root.win.act(() => root.shown ? root.backend.conceal() : root.backend.reveal())
                    }
                    Button {
                        objectName: "copyPassword"
                        push: true
                        enabled: !root.backend.waiting
                        text: qsTr("Copy")
                        Accessible.name: qsTr("Copy the password")
                        onClicked: root.win.act(() => root.backend.copyPassword())
                    }
                }
                Fact {
                    id: changed
                    visible: value !== ""
                    //: The date a password was last changed.
                    label: qsTr("Changed")
                    value: root.entry.changed ?? ""
                    last: !profile.visible
                }
                Fact {
                    id: profile
                    visible: value !== ""
                    //: The browser's profile that a password belongs to.
                    label: qsTr("Profile")
                    value: root.entry.profile ?? ""
                    last: true
                }
            }
        }

        Row {
            spacing: Tokens.spacingSm

            Button {
                objectName: "edit"
                visible: root.login
                enabled: !root.backend.waiting
                push: true
                text: qsTr("Edit…")
                onClicked: root.win.act(() => root.backend.edit())
            }
            Button {
                objectName: "delete"
                push: true
                destructive: true
                text: qsTr("Delete…")
                onClicked: root.win.askDelete()
            }
        }
    }
}
