import QtQuick
import Grassfield.Ui

// An iPhone, whose notifications come over Bluetooth by themselves (docs/specs/connect.md CN-16): its switch and where it is, in the pane
// and in the sheet that adds one.
SettingsRow {
    id: root

    required property string address
    required property string name
    required property bool allowed
    required property string where // Connect.ALERT_STATES

    signal turned(bool on)

    title: qsTr("Notifications of “%1”").arg(root.name)
    subtitle: !root.allowed ? "" : root.where === "live" ? qsTr("Connected") : root.where === "waiting" ? qsTr("Connected – nothing received yet") : qsTr("Not Connected")
    symbol: "phone"

    Toggle {
        objectName: "alerts-" + root.address
        accessibleName: root.title
        checked: root.allowed
        onToggled: c => root.turned(c)
    }
}
