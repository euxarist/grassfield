pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Privacy.js" as Privacy

// Privacy & Security > What Grassfield Sends and Keeps (docs/specs/privacy.md, Q-153): the project's privacy notice, whole, from the file
// the package installs (PRIVACY.md, or PRIVACY.fr.md for a session in French). The same text is in the repository and on the website.
Sheet {
    id: root

    required property var backend

    readonly property string folder: "/usr/share/doc/grassfield/"
    readonly property string file: String(root.backend.entryLanguage || Qt.uiLanguage || Qt.locale().name).startsWith("fr") ? "PRIVACY.fr.md" : "PRIVACY.md"
    readonly property string text: root.shown ? Privacy.readable(root.backend.readText(root.folder + root.file).text) : ""

    title: qsTr("What Grassfield Sends and Keeps")
    message: qsTr("Every service Grassfield contacts, what it is told, and what stays on this computer.")
    confirmText: qsTr("Done")
    showCancel: false

    bodyComponent: Component {
        PlainTextBox {
            text: root.text
            accessibleName: qsTr("Privacy notice")
        }
    }
}
