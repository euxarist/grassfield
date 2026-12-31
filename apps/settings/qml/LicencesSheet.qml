pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// About > Licences… (audit 2, A2a-36): in a few words what Grassfield and what it ships are under, then the files the package installs,
// whole and as they are (in English): Grassfield's licence, the other people's work it holds, its pictures, icons and sounds. The text
// can be selected and copied.
Sheet {
    id: root

    required property var backend

    readonly property string folder: "/usr/share/licenses/grassfield-desktop/"
    property string file: "LICENSE"
    readonly property string text: root.shown ? root.backend.readText(root.folder + root.file).text : ""

    title: qsTr("Licences")
    message: qsTr("Grassfield’s code is free: anyone may use it, study it, change it and share it (MIT licence). Its own typefaces are free too (Open Font License). Grassfield also uses the work of others: the Inter typeface (Open Font License), app icons by Vince Liuice and others (GPL 3), photographs whose authors are named in Wallpaper, and parts of Omarchy (MIT). Much of the code and of the drawings was made with an AI assistant, Claude, under its author’s direction.")
    confirmText: qsTr("Done")
    showCancel: false

    onShownChanged: if (root.shown)
        root.file = "LICENSE"

    bodyComponent: Component {
        Column {
            spacing: Tokens.spacingMd

            SegmentedControl {
                width: parent.width
                fill: true
                accessibleName: qsTr("Licence")
                model: [{id: "LICENSE", text: qsTr("Grassfield")}, {id: "THIRD_PARTY.md", text: qsTr("Other software")}, {id: "BRANDING.md", text: qsTr("Pictures")}]
                value: root.file
                onPicked: id => root.file = id
            }

            PlainTextBox {
                width: parent.width
                text: root.text
                accessibleName: qsTr("Licence")
            }
        }
    }
}
