pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// Settings > Profiles (cahier des charges R-6.18.1 to R-6.18.5; ADR-0115; docs/specs/profiles.md): the profile that is on (profiles.active, which
// the shell applies) and the list (profiles.list). A profile's row opens its own pane (ProfilePage), "profiles/<id>".
SettingsPage {
    id: root

    required property var store

    // A profile's pane.
    signal profileRequested(string id)

    title: qsTr("Profiles")
    headingDetail: qsTr("A profile changes several things at once, and gives them back when it ends.")

    readonly property var list: root.store.value("profiles.list")
    readonly property string active: root.store.value("profiles.active")
    readonly property bool lacksOne: ProfileRules.BUILTIN.some(id => ProfileRules.find(root.list, id) === null)

    // What a profile says, in a line: what starts it by itself, else what it changes.
    function summary(p: var): string {
        const starts = [p.hours.on ? qsTr("at set hours") : "", p.network !== "" ? qsTr("on the network “%1”").arg(p.network) : "", p.camera ? qsTr("with the camera") : "", p.meeting ? qsTr("during a meeting") : ""].filter(t => t !== "");
        if (starts.length > 0)
            return qsTr("Starts %1", "%1: when a profile starts by itself, as: at set hours, with the camera").arg(Qt.locale().createSeparatedList(starts));
        const changes = [p.calm !== "leave" ? qsTr("Calm") : "", p.appearance !== "leave" ? qsTr("appearance") : "", p.wallpaper !== null ? qsTr("wallpaper") : "", p.dock ? qsTr("Dock") : "",
            p.awake ? qsTr("stay awake") : "", p.groups !== "leave" ? qsTr("windows") : "", p.set !== "" ? qsTr("Mise en Place") : ""].filter(t => t !== "");
        return changes.length > 0 ? qsTr("Changes: %1", "%1: what a profile changes, as: Calm, appearance, Dock").arg(changes.join(", ")) : qsTr("Changes nothing yet");
    }

    function add(): void {
        let name = qsTr("New Profile");
        for (let n = 2; root.list.some(p => p.name === name); n++)
            name = qsTr("New Profile %1").arg(n);
        const next = ProfileRules.added(root.list, name);
        if (next === root.list)
            return;
        root.store.set("profiles.list", next);
        root.profileRequested(next[next.length - 1].id);
    }

    SettingsGroup {
        SettingsRow {
            title: qsTr("Profile on now")
            ComboBox {
                objectName: "profileActive"
                inline: true
                accessibleName: qsTr("Profile on now")
                model: [{id: "", text: qsTr("None", "no profile is on")}].concat(root.list.map(p => ({id: p.id, text: ProfileRules.nameOf(p)})))
                value: root.active
                onPicked: id => root.store.set("profiles.active", id)
            }
        }
    }

    SettingsGroup {
        footnote: qsTr("Quick Settings and Search turn a profile on too. One that starts by itself never opens an app, and turning it off holds until the next time.")

        Repeater {
            model: root.list

            delegate: SettingsRow {
                id: row
                required property var modelData

                objectName: "profileRow"
                navigation: true
                title: ProfileRules.nameOf(row.modelData)
                subtitle: root.summary(row.modelData)
                symbol: ProfileRules.symbolOf(row.modelData)
                valueText: root.active === row.modelData.id ? qsTr("On") : ""
                onClicked: root.profileRequested(row.modelData.id)
            }
        }

        SettingsRow {
            objectName: "profileAdd"
            activatable: true
            enabled: root.list.length < ProfileRules.MAX
            title: qsTr("Add a Profile…")
            symbol: "plus"
            onClicked: root.add()
        }

        SettingsRow {
            objectName: "profileBack"
            visible: root.lacksOne
            activatable: true
            title: qsTr("Bring Back the Profiles of Grassfield")
            symbol: "undo"
            onClicked: root.store.set("profiles.list", ProfileRules.withBuiltin(root.list, SettingsContract.DEFAULTS["profiles.list"]))
        }
    }
}
