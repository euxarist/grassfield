import QtQuick
import Grassfield.Ui
import "Connect.js" as Connect

// A device nearby that is not paired: its name, whether a question is under way, and Pair… or Answer…, in the pane and in the guide that adds
// a phone (docs/specs/connect.md CN-3, CN-24).
SettingsRow {
    id: root

    required property string device
    required property string name
    required property string kind
    required property string pairing

    // The person has to compare the codes and answer.
    readonly property bool waits: root.pairing === "asking" || root.pairing === "confirming"

    signal pairRequested

    title: root.name
    subtitle: root.pairing === "asking" ? qsTr("Wants to pair with this computer") : root.pairing === "confirming" ? qsTr("Waiting for you to compare the codes") : root.pairing === "asked" ? qsTr("Waiting for its answer") : ""
    symbol: Connect.glyph(root.kind)

    Button {
        push: true
        primary: root.waits
        text: root.waits ? qsTr("Answer…") : qsTr("Pair…")
        Accessible.name: root.waits ? qsTr("Answer %1").arg(root.name) : qsTr("Pair with %1").arg(root.name)
        onClicked: root.pairRequested()
    }
}
