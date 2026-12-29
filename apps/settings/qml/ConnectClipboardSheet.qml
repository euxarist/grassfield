import QtQuick
import Grassfield.Ui

// Connect > the question that follows a pairing (docs/specs/connect.md CN-7): the clipboard is closed for a new device until the person
// says yes. Not Now leaves it closed; its switch stays in the device's sheet.
Sheet {
    id: root

    property string deviceId: ""
    property string name: ""
    // A phone or a tablet: its system lets no app read its clipboard in the background, so its copies need a tap there.
    property bool handheld: false

    signal share(string id)

    title: qsTr("Share the clipboard with “%1”?").arg(root.name)
    // The words of its switch in the device's sheet (ConnectDeviceSheet.lineOf), then that the answer is not for good.
    message: (root.handheld ? qsTr("What you copy here can be pasted there. What you copy there is sent from its KDE Connect app. What a password manager marks as secret stays here; any other password you copy goes too.")
                            : qsTr("What you copy on one can be pasted on the other. What a password manager marks as secret stays here; any other password you copy goes too.")) + " " + qsTr("You can change this at any time.")
    confirmText: qsTr("Share")
    cancelText: qsTr("Not Now")

    function openFor(id: string, name: string, handheld: bool): void {
        root.deviceId = id;
        root.name = name;
        root.handheld = handheld;
        // It comes by itself, when the other device accepts: for the time of a double click nothing answers, as with the code (ConnectPairSheet).
        root.holdInput = true;
        inputHold.restart();
        root.open();
    }

    Timer {
        id: inputHold
        interval: Application.styleHints.mouseDoubleClickInterval
        onTriggered: root.holdInput = false
    }

    onAccepted: root.share(root.deviceId)
}
