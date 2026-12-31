pragma ComponentBehavior: Bound
import qs.overlay.controlcenter
import qs.services
import QtQuick
import Quickshell
import Grassfield.Ui

// Expanded Profile section (R-6.18.1, ADR-0115): none, or one of the profiles, the one that is on checked. One that started by itself says so.
Column {
    id: root

    width: parent ? parent.width : implicitWidth
    spacing: Tokens.spacingXs

    ListRow {
        width: root.width
        text: qsTr("None", "no profile is on")
        selected: Profiles.applied === ""
        onActivated: Profiles.pick("")
    }

    Repeater {
        model: ScriptModel {
            values: Profiles.list.map(p => p.id)
        }

        delegate: ListRow {
            required property string modelData
            readonly property var profile: ProfileRules.find(Profiles.list, modelData)

            width: root.width
            text: ProfileRules.nameOf(profile)
            iconName: ProfileRules.symbolOf(profile)
            selected: Profiles.applied === modelData
            trailing: selected && Profiles.byItself ? qsTr("By itself", "the profile started without the person asking") : ""
            onActivated: Profiles.pick(modelData)
        }
    }

    Caption {
        x: Tokens.spacingSm
        width: root.width - 2 * Tokens.spacingSm
        wrapMode: Text.WordWrap
        text: qsTr("What a profile changes comes back when you turn it off.")
    }

    SettingsRow {
        width: root.width
        text: qsTr("Profile Settings…")
        section: "profiles"
    }
}
