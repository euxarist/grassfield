pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Calm.js" as Calm
import "Senders.js" as Senders
import "System.js" as System

// Profiles > a profile (R-6.18.2, R-6.18.3; ADR-0115; docs/specs/profiles.md): its name, what it changes and what starts it by itself. Each choice
// writes the profile's entry of profiles.list; the shell applies it at once when the profile is on.
SettingsPage {
    id: root

    required property var store
    required property var backend
    property var system: null
    property string profile: ""

    // The profile is no longer in the list.
    signal gone

    readonly property var list: root.store.value("profiles.list")
    // An empty one while the pane goes away.
    readonly property var own: ProfileRules.find(root.list, root.profile) ?? ProfileRules.blank(root.profile, "")
    readonly property string shownName: ProfileRules.nameOf(root.own)
    title: root.shownName

    function change(changes: var): void {
        const next = ProfileRules.changed(root.list, root.profile, changes);
        if (next !== root.list)
            root.store.set("profiles.list", next);
    }

    function rename(text: string): void {
        const name = text.trim();
        // The four of Grassfield take their word back from an empty name.
        if (name !== root.shownName)
            root.change({name: name});
        nameField.text = Qt.binding(() => root.shownName);
    }

    function changeHours(changes: var): void {
        root.change({hours: Object.assign({}, root.own.hours, changes)});
    }

    // The wallpaper in use, as a profile keeps it: its source and that source's one value.
    function wallpaperNow(): var {
        const source = root.store.value("wallpaper.source");
        return ProfileRules.wallpaperOf(source === "builtin" ? {source: source, artwork: root.store.value("wallpaper.artwork")}
            : source === "color" ? {source: source, color: root.store.value("wallpaper.color")} : {source: source, path: root.store.value("wallpaper.path")});
    }

    function wallpaperText(w: var): string {
        if (w === null)
            return "";
        if (w.source === "builtin")
            return {grassfield: qsTr("Grassfield"), meadow: qsTr("Meadow"), rows: qsTr("Field Rows"), ridgeline: qsTr("Ridgeline")}[w.artwork];
        return w.source === "color" ? w.color : w.path.replace(/^.*\//, "");
    }

    function timeText(minute: int): string {
        return Appearance.timeText(new Date(2000, 0, 1, Math.floor(minute / 60), minute % 60));
    }

    readonly property var leaveOnOff: [{id: "leave", text: qsTr("Leave as It Is")}, {id: "on", text: qsTr("On")}, {id: "off", text: qsTr("Off")}]
    // The sets of Mise en Place are the shell's (windows.sets, ADR-0079): no key of Settings', so read as the file has them.
    readonly property var sets: {
        void root.store.revision;
        const list = root.store.config?.windows?.sets;
        return Array.isArray(list) ? list.filter(s => s !== null && typeof s === "object" && typeof s.id === "string" && typeof s.name === "string") : [];
    }

    // ---- the senders, as Settings > Calm lists them ----

    property var seenApps: []
    property var pictures: ({})
    readonly property string appsFile: root.backend.configFile.replace(/[^/]*$/, "notification-apps.json")
    readonly property var apps: NotificationPrefs.appsToList(root.seenApps.concat(NotificationPrefs.normalizeNames(root.own.apps)).filter(n => Senders.isApp(n)), [])

    // ---- the network in use ----

    property string networkNow: ""
    readonly property var networks: [{id: "", text: qsTr("No")}].concat([root.networkNow, root.own.network].filter((n, i, all) => n !== "" && all.indexOf(n) === i).map(n => ({id: n, text: n})))

    Component.onCompleted: {
        const f = root.backend.readText(root.appsFile);
        root.seenApps = f.exists && f.ok ? Senders.names(f.text) : [];
        if (typeof root.backend.readDesktopEntries === "function")
            root.backend.readDesktopEntries(root.backend.applicationDirs, "profile.apps");
        if (root.system !== null)
            root.system.queryBus("wifi.state", "profile.wifi");
    }

    Connections {
        target: root.backend
        ignoreUnknownSignals: true

        function onDesktopEntriesRead(tag: string, entries: var): void {
            if (tag === "profile.apps")
                root.pictures = Senders.pictures(entries);
        }

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag !== "profile.wifi" || !ok)
                return;
            const now = System.parseWifiState(output)?.networks.find(n => n.active);
            root.networkNow = now !== undefined && now.valid && ProfileRules.lineOk(now.ssid, ProfileRules.MAX_NETWORK) ? now.ssid : "";
        }
    }

    SettingsGroup {
        SettingsRow {
            title: qsTr("Use this profile")
            symbol: ProfileRules.symbolOf(root.own)

            Toggle {
                objectName: "profileOn"
                accessibleName: qsTr("Use this profile")
                checked: root.store.value("profiles.active") === root.profile
                onToggled: c => root.store.set("profiles.active", c ? root.profile : "")
            }
        }

        SettingsRow {
            title: qsTr("Name")

            // The name reads as text and becomes a field while it is edited (AboutPage's): Return or leaving it applies, Escape gives it back.
            TextField {
                id: nameField
                objectName: "profileName"
                width: Math.min(Tokens.settingsGroupLabelWidth * 2, Math.max(Tokens.settingsGroupLabelWidth, contentWidth + leftPadding + rightPadding))
                horizontalAlignment: TextInput.AlignRight
                fieldColor: activeFocus ? (Appearance.dark ? Appearance.withAlpha(Appearance.colors.fill, Appearance.fillOpacity) : Appearance.colors.windowBackground) : "transparent"
                fieldBorder: activeFocus && !Appearance.dark
                leftPadding: activeFocus ? Tokens.spacingSm : 0
                rightPadding: activeFocus ? Tokens.spacingSm : 0
                maximumLength: ProfileRules.MAX_NAME
                accessibleName: qsTr("Profile name")
                text: root.shownName
                onAccepted: root.rename(text)
                onActiveFocusChanged: if (!activeFocus)
                    root.rename(text)
                Keys.onEscapePressed: {
                    text = root.shownName;
                    focus = false;
                }
            }
        }
    }

    SettingsGroup {
        caption: qsTr("What It Changes")
        footnote: qsTr("Each thing comes back when the profile ends, except what you changed meanwhile. The Dock you arrange during the profile stays the profile’s.")

        SettingsRow {
            title: qsTr("Calm")
            ComboBox {
                objectName: "profileCalm"
                inline: true
                accessibleName: qsTr("Calm")
                model: root.leaveOnOff
                value: root.own.calm
                onPicked: id => root.change({calm: id})
            }
        }

        SettingsRow {
            title: qsTr("Appearance")
            ComboBox {
                inline: true
                accessibleName: qsTr("Appearance")
                model: [root.leaveOnOff[0], {id: "light", text: qsTr("Light")}, {id: "dark", text: qsTr("Dark")}, {id: "auto", text: qsTr("Auto")}]
                value: root.own.appearance
                onPicked: id => root.change({appearance: id})
            }
        }

        SettingsRow {
            title: qsTr("A wallpaper of its own")
            subtitle: root.own.wallpaper !== null ? root.wallpaperText(root.own.wallpaper) : qsTr("The one you have now, when you turn this on")

            Button {
                visible: root.own.wallpaper !== null && JSON.stringify(root.own.wallpaper) !== JSON.stringify(root.wallpaperNow())
                anchors.verticalCenter: parent.verticalCenter
                push: true
                text: qsTr("Take the One in Use")
                onClicked: root.change({wallpaper: root.wallpaperNow()})
            }

            Toggle {
                objectName: "profileWallpaper"
                accessibleName: qsTr("A wallpaper of its own")
                checked: root.own.wallpaper !== null
                onToggled: c => root.change({wallpaper: c ? root.wallpaperNow() : null})
            }
        }

        SettingsRow {
            title: qsTr("A Dock of its own")
            subtitle: qsTr("Arrange it while the profile is on")
            Toggle {
                accessibleName: qsTr("A Dock of its own")
                checked: root.own.dock
                onToggled: c => root.change({dock: c})
            }
        }

        SettingsRow {
            title: qsTr("Stay awake")
            subtitle: qsTr("The display stays on and does not lock by itself")
            Toggle {
                accessibleName: qsTr("Stay awake")
                checked: root.own.awake
                onToggled: c => root.change({awake: c})
            }
        }

        SettingsRow {
            title: qsTr("Windows by work group")
            ComboBox {
                inline: true
                accessibleName: qsTr("Windows by work group")
                model: root.leaveOnOff
                value: root.own.groups
                onPicked: id => root.change({groups: id})
            }
        }

        SettingsRow {
            title: qsTr("Open a Mise en Place")
            subtitle: root.sets.length > 0 ? qsTr("When you choose the profile, never when it starts by itself") : qsTr("Save one first, with Search")
            ComboBox {
                objectName: "profileSet"
                inline: true
                enabled: root.sets.length > 0
                accessibleName: qsTr("Open a Mise en Place")
                model: [{id: "", text: qsTr("No")}].concat(root.sets.map(s => ({id: s.id, text: s.name})))
                value: root.own.set
                onPicked: id => root.change({set: id})
            }
        }
    }

    SettingsGroup {
        visible: root.own.calm === "on"
        caption: qsTr("Also Allowed During Calm")
        footnote: root.apps.length === 0 ? qsTr("Apps appear here after they send a notification.") : qsTr("Besides the apps allowed in Calm.")

        Repeater {
            model: Senders.rows(root.apps)

            delegate: SettingsRow {
                id: appRow
                required property var modelData

                title: appRow.modelData.title
                useAppIcon: true
                appIcon: Senders.iconFor(appRow.modelData.names[0], root.pictures)

                Toggle {
                    accessibleName: qsTr("Allow %1 during Calm").arg(appRow.modelData.title)
                    checked: appRow.modelData.names.every(n => NotificationPrefs.allowedIn(root.own.apps, n))
                    onToggled: c => root.change({apps: appRow.modelData.names.reduce((list, n) => NotificationPrefs.withAllowed(list, n, c), root.own.apps)})
                }
            }
        }
    }

    SettingsGroup {
        caption: qsTr("Starts by Itself")
        footnote: qsTr("A meeting needs an account in Agenda. A camera or a meeting comes before a network, and a network before the hours. Nothing starts or ends while the computer is locked.")

        SettingsRow {
            title: qsTr("While the camera is in use")
            Toggle {
                objectName: "profileCamera"
                accessibleName: qsTr("While the camera is in use")
                checked: root.own.camera
                onToggled: c => root.change({camera: c})
            }
        }

        SettingsRow {
            title: qsTr("During a meeting of the agenda")
            Toggle {
                accessibleName: qsTr("During a meeting of the agenda")
                checked: root.own.meeting
                onToggled: c => root.change({meeting: c})
            }
        }

        SettingsRow {
            title: qsTr("On a Wi-Fi network")
            subtitle: root.networks.length < 2 ? qsTr("Connect to the network first") : ""
            ComboBox {
                objectName: "profileNetwork"
                inline: true
                enabled: root.networks.length > 1
                accessibleName: qsTr("On a Wi-Fi network")
                model: root.networks
                value: root.own.network
                onPicked: id => root.change({network: id})
            }
        }

        SettingsRow {
            title: qsTr("At set hours")
            Toggle {
                objectName: "profileHours"
                accessibleName: qsTr("At set hours")
                checked: root.own.hours.on
                onToggled: c => root.changeHours({on: c})
            }
        }

        SettingsRow {
            visible: root.own.hours.on
            title: qsTr("From")
            ComboBox {
                inline: true
                accessibleName: qsTr("The profile starts at")
                model: Calm.timeChoices(root.own.hours.from, m => root.timeText(m))
                value: String(root.own.hours.from)
                onPicked: id => {
                    if (Calm.minuteOf(id) >= 0)
                        root.changeHours({from: Calm.minuteOf(id)});
                }
            }
        }

        SettingsRow {
            visible: root.own.hours.on
            title: qsTr("To")
            ComboBox {
                inline: true
                accessibleName: qsTr("The profile ends at")
                model: Calm.timeChoices(root.own.hours.until, m => root.timeText(m))
                value: String(root.own.hours.until)
                onPicked: id => {
                    if (Calm.minuteOf(id) >= 0)
                        root.changeHours({until: Calm.minuteOf(id)});
                }
            }
        }

        SettingsRow {
            visible: root.own.hours.on
            title: qsTr("Days")
            ComboBox {
                inline: true
                accessibleName: qsTr("The profile’s days")
                model: [{id: "everyDay", text: qsTr("Every Day")}, {id: "weekdays", text: qsTr("Weekdays")}, {id: "weekends", text: qsTr("Weekends")}]
                value: root.own.hours.days
                onPicked: id => root.changeHours({days: id})
            }
        }
    }

    SettingsGroup {
        SettingsRow {
            objectName: "profileRemove"
            activatable: true
            title: qsTr("Remove This Profile")
            symbol: "trash"
            onClicked: {
                const id = root.profile;
                root.gone();
                root.store.set("profiles.list", ProfileRules.removed(root.list, id));
            }
        }
    }
}
