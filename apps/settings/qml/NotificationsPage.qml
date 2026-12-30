pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Calm.js" as Calm
import "Senders.js" as Senders

// Settings > Notifications (docs/audits/settings-parity-2026-10-26.md § Notifications): the header
// card, the Notifications panel (what it is, then how previews show and how long the panel keeps notifications), and the
// apps that have sent notifications, each opening its own sub-pane (appRequested; Main shows NotificationAppPage). Calm (Q-42)
// has its own pane.
SettingsPage {
    id: root

    required property var store
    // Settings Backend: reads notification-apps.json (the apps that have sent a notification, written by the shell).
    required property var backend

    signal appRequested(string name)

    title: qsTr("Notifications")
    // What the pane holds, under its heading (the one pane header form; UI audit of 2026-12-09, 5.10).
    headingDetail: qsTr("Choose how notifications appear, how long they are kept, and how each app’s notifications show.")

    // The senders the shell has seen (names only), refreshed when the shell rewrites the file.
    property var seenApps: []
    readonly property string appsFile: root.backend.configFile.replace(/[^/]*$/, "notification-apps.json")
    readonly property var overrides: root.store.value("notifications.appPreviews")
    // Seen apps and apps with an own setting, once each, by name.
    readonly property var apps: NotificationPrefs.appsToList(root.seenApps, root.overrides)
    readonly property var styles: root.store.value("notifications.appStyles")

    function loadApps(): void {
        const f = root.backend.readText(root.appsFile);
        root.seenApps = f.exists && f.ok ? Senders.names(f.text) : [];
    }

    // The apps' pictures by the names they go by (Senders.pictures), read off the GUI thread.
    property var pictures: ({})

    function iconFor(name: string): string {
        return Senders.iconFor(name, root.pictures);
    }

    function styleText(id: string): string {
        return id === "alerts" ? qsTr("Alerts") : id === "none" ? qsTr("None") : qsTr("Banners");
    }

    function previewText(id: string): string {
        return id === "always" ? qsTr("Always") : id === "unlocked" ? qsTr("When Unlocked") : qsTr("Never");
    }

    // What an app's notifications do, under its name: its alert style, and its previews
    // when it has its own setting.
    function summary(name: string): string {
        const style = root.styleText(NotificationPrefs.styleFor(root.styles, name));
        const previews = NotificationPrefs.valueFor(root.overrides, name);
        return previews === "default" ? style : qsTr("%1, previews: %2").arg(style).arg(root.previewText(previews));
    }

    Component.onCompleted: {
        root.backend.watch(root.appsFile);
        root.loadApps();
        if (typeof root.backend.readDesktopEntries === "function")
            root.backend.readDesktopEntries(root.backend.applicationDirs, "notifications.apps");
    }

    Connections {
        target: root.backend
        ignoreUnknownSignals: true

        function onDesktopEntriesRead(tag: string, entries: var): void {
            if (tag === "notifications.apps")
                root.pictures = Senders.pictures(entries);
        }

        function onFileChanged(p: string): void {
            if (p === root.appsFile)
                root.loadApps();
        }
    }


    SettingsGroup {
        caption: qsTr("The Feed")
        captionDetail: qsTr("The Feed shows your notifications on the right of the screen. Click the clock in the menu bar to show or hide it.")

        SettingsRow {
            title: qsTr("Show previews")
            ComboBox {
                inline: true
                accessibleName: qsTr("Show previews")
                model: [{id: "always", text: qsTr("Always")}, {id: "unlocked", text: qsTr("When Unlocked")}, {id: "never", text: qsTr("Never")}]
                value: root.store.value("notifications.previews")
                onPicked: id => root.store.set("notifications.previews", id)
            }
        }

        // Grassfield's own: how long the panel keeps notifications after a restart (the text of an app whose previews are
        // Never is not kept).
        SettingsRow {
            title: qsTr("Keep history")
            ComboBox {
                inline: true
                accessibleName: qsTr("Keep history")
                model: [{id: "week", text: qsTr("1 Week")}, {id: "day", text: qsTr("1 Day")}, {id: "never", text: qsTr("Never")}]
                value: root.store.value("notifications.history")
                onPicked: id => root.store.set("notifications.history", id)
            }
        }
    }

    // Your Day (R-6.19.10 to R-6.19.13; ADR-0116; docs/specs/day.md).
    SettingsGroup {
        objectName: "dayGroup"
        caption: qsTr("Your Day")
        captionDetail: qsTr("Your agenda, the tasks that come first and the weather, in a few sentences made on this computer.")

        SettingsRow {
            place: "day"
            title: qsTr("Show it at the top of the Feed")
            Toggle {
                objectName: "dayCard"
                accessibleName: qsTr("Show Your Day at the top of the Feed")
                checked: root.store.value("day.card") === true
                onToggled: c => root.store.set("day.card", c)
            }
        }

        SettingsRow {
            title: qsTr("Tell me in the morning")
            subtitle: qsTr("One notification a day, at this hour or when you open your session a little later.")
            Toggle {
                objectName: "dayNotice"
                accessibleName: qsTr("Tell me Your Day in the morning")
                checked: root.store.value("day.notice") === true
                onToggled: c => root.store.set("day.notice", c)
            }
        }

        SettingsRow {
            visible: root.store.value("day.notice") === true
            title: qsTr("At", "the hour of the morning’s notification")
            ComboBox {
                objectName: "dayAt"
                inline: true
                accessibleName: qsTr("Your Day comes at")
                model: Calm.timeChoices(root.store.value("day.at"), m => Appearance.timeText(new Date(2000, 0, 1, Math.floor(m / 60), m % 60)))
                value: String(root.store.value("day.at"))
                onPicked: id => {
                    if (Calm.minuteOf(id) >= 0)
                        root.store.set("day.at", Calm.minuteOf(id));
                }
            }
        }

        SettingsRow {
            title: qsTr("Remind me of an event")
            subtitle: qsTr("For the calendars of Settings › Agenda.")
            ComboBox {
                objectName: "dayMeetings"
                inline: true
                accessibleName: qsTr("Remind me of an event")
                model: [{id: "0", text: qsTr("Never")}].concat([5, 10, 15, 30].map(m => ({id: String(m), text: qsTr("%n minutes before", "", m)})))
                value: String(root.store.value("day.meetings"))
                onPicked: id => root.store.set("day.meetings", Number(id))
            }
        }
    }

    SettingsGroup {
        caption: qsTr("App Notifications")
        footnote: root.apps.length === 0 ? qsTr("Apps appear here after they send a notification.") : ""

        Repeater {
            model: root.apps

            delegate: SettingsRow {
                navigation: true
                required property string modelData

                title: Senders.shownName(modelData)
                subtitle: root.summary(modelData)
                useAppIcon: true
                appIcon: root.iconFor(modelData)
                onClicked: root.appRequested(modelData)
            }
        }
    }
}
