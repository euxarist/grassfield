pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// What an import will do, line by line, before anything is written: the site, the user name, and what happens to them. Never a password.
Sheet {
    id: root

    required property var backend
    property int added: 0
    property int changed: 0
    property int skipped: 0
    readonly property int count: root.added + root.changed

    title: root.count === 1 ? qsTr("Import 1 Password?") : root.count > 1 ? qsTr("Import %n Passwords?", "", root.count) : qsTr("Nothing to Import")
    message: [root.added > 0 ? qsTr("%n added.", "", root.added) : "", root.changed > 0 ? qsTr("%n changed: the file’s password takes the place of the Vault’s.", "", root.changed) : "",
        root.skipped > 0 ? qsTr("%n left out.", "", root.skipped) : ""].filter(text => text !== "").join(" ")
    panelWidth: Tokens.passwordsPlanWidth
    confirmText: root.count > 0 ? qsTr("Import") : qsTr("Continue")
    confirmEnabled: !root.backend.working
    onAccepted: root.backend.applyPlan()
    onCanceled: root.backend.dropPlan()

    function openFor(added: int, changed: int, skipped: int): void {
        root.added = added;
        root.changed = changed;
        root.skipped = skipped;
        root.open();
    }

    function said(what: string): string {
        switch (what) {
        case "added":
            return qsTr("Added");
        case "changed":
            return qsTr("Password changed");
        case "same":
            return qsTr("Already there");
        case "twice":
            return qsTr("Twice in the file");
        case "user":
            return qsTr("User name cannot be kept");
        case "many":
            return qsTr("Too many addresses");
        case "password":
            return qsTr("No password to keep");
        }
        return qsTr("Not a website");
    }

    component Lines: Rectangle {
        height: Tokens.passwordsPlanHeight
        radius: Tokens.radiusControl
        color: Appearance.colors.groupFill
        border.width: Appearance.increaseContrast ? Tokens.controlBorderWidth : 0
        border.color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)

        ListView {
            id: list
            objectName: "planRows"
            anchors.fill: parent
            anchors.margins: Tokens.spacingSm
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.backend.plan
            activeFocusOnTab: true
            currentIndex: 0
            Accessible.role: Accessible.List
            Accessible.name: qsTr("What the import does")
            ScrollBar.vertical: ScrollBar {}

            KeyFocus {
                id: keys
            }
            FocusRing {
                visible: keys.active
            }

            delegate: Item {
                id: line
                required property var row
                width: ListView.view.width - Tokens.spacingSm
                height: Tokens.passwordsFactHeight
                Accessible.role: Accessible.ListItem
                Accessible.name: qsTr("%1, %2, %3", "a site, a user name, and what happens to them").arg(line.row.site).arg(line.row.user).arg(what.text)

                ElidedText {
                    id: siteText
                    width: parent.width - what.width - Tokens.spacingSm
                    y: Math.round((parent.height - height - userText.height) / 2)
                    text: line.row.site
                    textFormat: Text.PlainText
                    maximumLineCount: 1
                    color: Appearance.colors.text
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.typographyBodySize
                    Accessible.ignored: true
                }
                ElidedText {
                    id: userText
                    anchors.top: siteText.bottom
                    width: siteText.width
                    text: line.row.user
                    textFormat: Text.PlainText
                    maximumLineCount: 1
                    color: Appearance.windowSecondary
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.typographyCaptionSize
                    font.weight: Tokens.typographySmallWeight
                    Accessible.ignored: true
                }
                Text {
                    id: what
                    objectName: "what"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.said(line.row.what)
                    textFormat: Text.PlainText
                    color: line.row.what === "added" || line.row.what === "changed" ? Appearance.colors.text : Appearance.windowSecondary
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.typographyCaptionSize
                    font.weight: Tokens.typographySmallWeight
                    Accessible.ignored: true
                }
            }
        }
    }

    bodyComponent: Component {
        Lines {}
    }
}
