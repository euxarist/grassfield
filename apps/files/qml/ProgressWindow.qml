pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// The copy window (FP-68): one row per running copy, move or deletion with the document icon,
// "Copying “name” to “Desktop”", the bar, "41.9 MB of 111.6 MB – About 10 seconds" and the stop button (FilesApp.jobs,
// cancelJob). Main.qml shows it once a job has run for Tokens.filesProgressShowDelay and hides it when none is left.
Window {
    id: root

    required property var app

    title: qsTr("Copy")
    width: Tokens.filesProgressWindowWidth
    height: chrome.height + Math.max(1, rows.count) * Tokens.filesProgressRowHeight
    minimumWidth: Tokens.filesProgressWindowWidth
    minimumHeight: height
    maximumHeight: height
    color: Appearance.windowFill
    // ADR-0015: the window draws its own chrome (the titlebar style of grassfield-ui), as Get Info.
    property string gfChromeRole: "info"

    UnifiedToolbar {
        id: chrome
        width: parent.width
        window: root
        style: "titlebar"
        showTitle: false
        doubleClickAction: root.app.titlebarDoubleClick
        canMinimize: root.app.canMinimize
    }

    Column {
        y: chrome.height
        width: parent.width

        Repeater {
            id: rows
            model: root.app.jobs

            delegate: Item {
                id: row
                required property var modelData
                width: root.width
                height: Tokens.filesProgressRowHeight
                Accessible.role: Accessible.Grouping
                Accessible.name: row.modelData.title

                Icon {
                    x: Tokens.filesProgressIconInset
                    anchors.verticalCenter: parent.verticalCenter
                    name: "document"
                    size: Tokens.filesProgressIconSize
                    color: Appearance.windowSecondary
                }

                ElidedText {
                    textFormat: Text.PlainText
                    x: Tokens.filesProgressTextInset
                    y: Tokens.filesProgressTitleCenter - height / 2
                    width: parent.width - x - Tokens.filesProgressBarEnd
                    elide: Text.ElideMiddle
                    text: row.modelData.title
                    color: Appearance.colors.text
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.typographyBodySize
                }

                // The bar: the accent over a light track; a job that tells no amount yet sweeps (indeterminate: it is still
                // looking through what it has to copy).
                ProgressBar {
                    id: track
                    x: Tokens.filesProgressTextInset
                    y: Tokens.filesProgressBarCenter - height / 2
                    width: parent.width - x - Tokens.filesProgressBarEnd
                    height: Tokens.filesProgressBarHeight
                    from: 0
                    to: 100
                    value: Math.max(0, row.modelData.percent)
                    indeterminate: row.modelData.percent < 0
                    accessibleName: row.modelData.title
                }

                ElidedText {
                    textFormat: Text.PlainText
                    x: Tokens.filesProgressTextInset
                    y: Tokens.filesProgressDetailCenter - height / 2
                    width: track.width
                    text: row.modelData.detail
                    color: Appearance.windowSecondary
                    font.family: Appearance.fontFamily
                    font.pixelSize: Tokens.typographyBodySize
                }

                // Stop: the compact icon button with the one close symbol (docs/design-system.md section 12.7: no filled disc with a
                // knocked-out cross; UI audit of 2026-12-12, K3 and K14).
                ToolButton {
                    anchors.right: parent.right
                    anchors.rightMargin: Tokens.filesProgressStopInset
                    y: Tokens.filesProgressBarCenter - height / 2
                    compact: true
                    iconName: "close-glyph"
                    tint: Appearance.windowSecondary
                    accessibleName: qsTr("Stop")
                    onClicked: root.app.cancelJob(row.modelData.id)
                }
            }
        }
    }
}
