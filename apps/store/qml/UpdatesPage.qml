pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Store.js" as Store

// Updates (spec SR24, SR25; ADR-0037 d, step 4).
//   - Check Now on the title's line: the shell's check (ADR-0033 d.7), pacman -Qu and Flathub's.
//   - The system, one card (ADR-0102): its state (Store.updatesState), then what Software Update found (software-update.json): the Grassfield and Omarchy releases, the installed apps
//     the next system update upgrades, each "Updates with the system" (never one by one: no partial upgrade, S4, S12), the
//     other system packages; Update All… opens Software Update, which updates the whole system with its password and its
//     progress (SD32); Software Update… when only it can act (updates blocked, not set up).
//   - Flatpak apps (Flathub on): their updates (flatpak remote-ls --updates, S31), each with Update, and Update All for the
//     group; the runtimes' updates counted. An update that asks for more than the installed version (ADR-0049) says
//     "Asks for more: …" and Update All leaves it out: its own Update shows what it asks for.
ScrollPage {
    id: root

    // StoreBackend::updates.
    property var updates: ({state: "unknown"})

    signal opened(string id)
    signal checkRequested
    signal softwareUpdateRequested
    signal flatpakUpdateAllRequested

    readonly property var apps: root.updates.apps || []
    readonly property var flatpak: root.updates.flatpak || ({on: false})
    readonly property var flatpakApps: root.flatpak.apps || []
    readonly property string systemAction: Store.systemAction(root.updates)

    title: qsTr("Updates")
    Accessible.role: Accessible.Pane
    Accessible.name: root.title

    // Asked again: on the title's line, for the system and Flathub both.
    titleActions: Button {
        push: true
        text: qsTr("Check Now")
        enabled: !root.updates.checking && root.flatpak.state !== "checking"
        onClicked: root.checkRequested()
    }

    // ---- The system (Software Update's): one card, its state and its one button, the releases it names, the installed apps it
    // updates, what else it holds.
    Column {
        width: root.contentWidth
        spacing: Tokens.storeShelfTitleGap

        SectionHeading {
            width: parent.width
            visible: root.flatpak.on
            text: qsTr("System")
        }

        Rectangle {
            objectName: "systemCard"
            width: parent.width
            implicitHeight: system.implicitHeight + 2 * Tokens.storeGroupPadding
            radius: Tokens.storeGroupRadius
            color: Appearance.colors.groupFill
            // Increase Contrast outlines it, as a group of Settings.
            border.width: Appearance.increaseContrast ? Tokens.controlBorderWidth : 0
            border.color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)

            Column {
                id: system
                readonly property var status: Store.updatesState(root.updates)
                x: Tokens.storeGroupPadding
                y: Tokens.storeGroupPadding
                width: parent.width - 2 * Tokens.storeGroupPadding
                spacing: Tokens.spacingMd

                Item {
                    width: parent.width
                    implicitHeight: Math.max(stateLines.implicitHeight, updateButton.visible ? updateButton.implicitHeight : 0)

                    Column {
                        id: stateLines
                        anchors.left: parent.left
                        anchors.right: updateButton.visible ? updateButton.left : parent.right
                        anchors.rightMargin: updateButton.visible ? Tokens.spacingLg : 0
                        anchors.verticalCenter: parent.verticalCenter

                        Text {
                            objectName: "updatesState"
                            width: parent.width
                            textFormat: Text.PlainText
                            text: system.status.title
                            wrapMode: Text.Wrap
                            lineHeightMode: Text.FixedHeight
                            lineHeight: Tokens.typographyBodyLineHeight
                            color: Appearance.colors.text
                            font.family: Appearance.fontFamily
                            font.pixelSize: Tokens.storeBodySize
                            font.weight: Tokens.typographyTitleWeight
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text
                        }

                        Text {
                            width: parent.width
                            visible: text !== ""
                            textFormat: Text.PlainText
                            text: system.status.detail
                            wrapMode: Text.Wrap
                            lineHeightMode: Text.FixedHeight
                            lineHeight: Tokens.typographyBodyLineHeight
                            color: Appearance.windowSecondary
                            font.family: Appearance.fontFamily
                            font.pixelSize: Tokens.storeBodySize
                        }
                    }

                    Button {
                        id: updateButton
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.systemAction !== ""
                        push: true
                        primary: root.systemAction === "update"
                        text: root.systemAction === "update" ? qsTr("Update All…") : qsTr("Updates…")
                        Accessible.description: qsTr("Opens Updates in Settings, which updates the whole system.")
                        onClicked: root.softwareUpdateRequested()
                    }
                }

                // The releases Software Update names.
                Repeater {
                    model: [{name: qsTr("Grassfield"), release: root.updates.grassfield}, {name: qsTr("Omarchy"), release: root.updates.omarchy}]
                        .filter(r => r.release && r.release.available)

                    delegate: Text {
                        required property var modelData
                        width: system.width
                        textFormat: Text.PlainText
                        text: qsTr("%1 %2 is available (installed: %3).").arg(modelData.name).arg(modelData.release.available).arg(modelData.release.installed || "?")
                        wrapMode: Text.Wrap
                        lineHeightMode: Text.FixedHeight
                        lineHeight: Tokens.typographyBodyLineHeight
                        color: Appearance.colors.text
                        font.family: Appearance.fontFamily
                        font.pixelSize: Tokens.storeBodySize
                    }
                }

                Column {
                    width: parent.width
                    visible: root.apps.length > 0

                    Repeater {
                        model: root.apps

                        delegate: UpdateRow {
                            required property var modelData
                            width: system.width
                            app: modelData
                            onOpened: id => root.opened(id)
                        }
                    }
                }

                Text {
                    width: parent.width
                    visible: (root.updates.otherCount || 0) > 0
                    textFormat: Text.PlainText
                    text: root.apps.length > 0 ? qsTr("Other system packages: %1").arg(root.updates.otherCount) : qsTr("System packages: %1").arg(root.updates.otherCount)
                    color: Appearance.windowSecondary
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.storeBodySize
                }

                // The last system update did not finish (S12): Software Update finishes it.
                Text {
                    width: Math.min(parent.width, Tokens.storeTextMaxWidth)
                    visible: (root.updates.unfinished || 0) > 0 && !root.updates.running
                    textFormat: Text.PlainText
                    text: qsTr("Some packages are newer in the repositories than on this computer. Nothing installs from the repositories until the system update is finished.")
                    wrapMode: Text.Wrap
                    lineHeightMode: Text.FixedHeight
                    lineHeight: Tokens.typographyBodyLineHeight
                    color: Appearance.colors.text
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.storeBodySize
                }
            }
        }

        Text {
            width: Math.min(root.contentWidth, Tokens.storeTextMaxWidth)
            textFormat: Text.PlainText
            text: qsTr("Apps from the repositories update with the whole system, in Settings › General › Updates.")
            wrapMode: Text.Wrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyCalloutLineHeight
            color: Appearance.windowSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.storeBadgeSize
        }
    }

    // ---- Flatpak apps (Flathub on): each one updates on its own, in the user's own folder (ADR-0037 d).
    Item {
        width: root.contentWidth
        visible: root.flatpak.on
        implicitHeight: Math.max(flatpakHeading.implicitHeight, updateAll.implicitHeight)

        SectionHeading {
            id: flatpakHeading
            anchors.left: parent.left
            anchors.right: updateAll.left
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Flatpak Apps")
        }

        Button {
            id: updateAll
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: root.flatpakApps.length > 0 || (root.flatpak.runtimes || 0) > 0
            push: true
            text: qsTr("Update All")
            enabled: (root.flatpak.block || "") === "" && root.flatpak.state !== "checking"
            Accessible.description: Store.getBlockText(root.flatpak.block || "", "flatpak")
            onClicked: root.flatpakUpdateAllRequested()
        }
    }

    Text {
        width: Math.min(root.contentWidth, Tokens.storeTextMaxWidth)
        visible: root.flatpak.on && text !== ""
        textFormat: Text.PlainText
        text: Store.flatpakUpdatesLine(root.flatpak)
        wrapMode: Text.Wrap
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyBodyLineHeight
        color: Appearance.windowSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.storeBodySize
    }

    // Update All leaves out what asks for more (ADR-0049): said once, under the group's line.
    Text {
        width: Math.min(root.contentWidth, Tokens.storeTextMaxWidth)
        visible: root.flatpak.on && root.flatpakApps.some(a => a.asksForMore === true)
        textFormat: Text.PlainText
        text: qsTr("Apps that ask for more than before update only when you update them one by one.")
        wrapMode: Text.Wrap
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyCalloutLineHeight
        color: Appearance.windowSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.storeBadgeSize
    }

    // An update that asks for more (ADR-0049) says so where its summary is: Update All leaves it to its own Update. One app per
    // line, as wide as the page: what it asks for is read there, not in a tooltip.
    AppGrid {
        width: root.contentWidth
        minColumnWidth: root.contentWidth
        visible: root.flatpak.on && root.flatpakApps.length > 0
        apps: root.flatpakApps.map(a => {
            const asks = Store.asksForMoreText(a);
            return asks === "" ? a : Object.assign({}, a, {summary: asks});
        })
        onOpened: id => root.opened(id)
    }
}
