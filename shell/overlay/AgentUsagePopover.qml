pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import qs.platform
import qs.services
import qs.overlay.controlcenter
import "../services/AgentUsageLogic.js" as Logic

// Agent Usage (docs/specs/menubar.md, "Agent Usage"): the status item's popover under the menu bar. It displays the records
// Omarchy's agent-usage collectors write (AgentUsage.qml): a rotating summary of the tokens and prompts, then one row per
// subscription with its limit meters, reset countdowns, balance and spend. Read-only: the agents themselves are managed by
// Omarchy; a click outside, Esc, or another bar popup closes it, and opening it refreshes old limit numbers.
FocusScope {
    id: root

    readonly property PanelMotion panelMotion: PanelMotion {
        enter: "none"
        fades: true
    }
    readonly property real pad: Tokens.agentUsagePadding
    readonly property var lines: AgentUsage.lines
    readonly property var phrases: Logic.summaryPhrases(AgentUsage.summary)
    readonly property string phrase: root.phrases.length > 0 ? root.phrases[root.phraseIndex % root.phrases.length] : qsTr("No activity recorded yet")
    property int phraseIndex: 0
    property double nowMs: Date.now()

    width: Tokens.agentUsagePopoverWidth
    height: Math.min(Tokens.agentUsagePopoverMaxHeight, column.implicitHeight + 2 * root.pad)
    opacity: root.panelMotion.opacity
    Accessible.role: Accessible.Window
    Accessible.name: qsTr("Agent Usage")

    Keys.onEscapePressed: Popups.close()
    // Left/Right: the previous or next status menu, as Now Playing.
    Keys.onLeftPressed: Popups.stepMenu(-1)
    Keys.onRightPressed: Popups.stepMenu(1)

    Component.onCompleted: {
        AgentUsage.opened();
        root.nowMs = Date.now();
    }
    onPhrasesChanged: if (root.phraseIndex >= root.phrases.length)
        root.phraseIndex = 0

    Timer {
        interval: Tokens.agentUsagePhraseIntervalMs
        running: root.phrases.length > 1
        repeat: true
        onTriggered: root.phraseIndex = (root.phraseIndex + 1) % root.phrases.length
    }

    // Reset countdowns and the last-updated line keep telling the truth while the popover sits open.
    Timer {
        interval: Tokens.agentUsageClockMs
        running: true
        repeat: true
        onTriggered: root.nowMs = Date.now()
    }

    // Swallows clicks on the popover itself (the Overlay closes on a click outside it).
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
    }

    Popover {
        anchors.fill: parent
    }

    Flickable {
        id: flick
        x: root.pad
        y: root.pad
        width: root.width - 2 * root.pad
        height: root.height - 2 * root.pad
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {}

        Column {
            id: column
            width: flick.width
            spacing: Tokens.spacingMd

            // Heading: the mark, the title, and the rotating summary of what the agents' tokens add up to.
            Row {
                width: parent.width
                spacing: Tokens.spacingSm

                Icon {
                    size: Tokens.agentUsageIconSize
                    anchors.verticalCenter: parent.verticalCenter
                    name: "sparkle"
                }

                Column {
                    width: parent.width - Tokens.agentUsageIconSize - Tokens.spacingSm
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Tokens.spacingXs

                    Label {
                        width: parent.width
                        text: qsTr("Agent Usage")
                        font.pixelSize: Tokens.typographyTitleSize
                        font.weight: Tokens.typographyTitleWeight
                    }

                    Caption {
                        width: parent.width
                        text: root.phrase
                    }
                }
            }

            Label {
                visible: root.lines.length === 0
                width: parent.width
                text: qsTr("No subscriptions found")
                wrapMode: Text.Wrap
            }

            Repeater {
                model: root.lines

                delegate: Column {
                    id: lineRow
                    required property var modelData

                    readonly property var balance: lineRow.modelData.balance
                    readonly property var spend: lineRow.modelData.spend
                    readonly property string meta: [lineRow.modelData.tierLabel, lineRow.modelData.accountName].filter(s => s !== "").join(" · ")
                    readonly property string note: Logic.providerNote(lineRow.modelData)

                    width: parent.width
                    spacing: Tokens.spacingSm

                    Row {
                        width: parent.width
                        spacing: Tokens.spacingSm

                        Rectangle {
                            width: Tokens.agentUsageBadgeSize
                            height: Tokens.agentUsageBadgeSize
                            radius: Tokens.radiusSmall
                            color: Appearance.chipFill
                            anchors.verticalCenter: parent.verticalCenter

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: String(lineRow.modelData.providerName || "?").trim().charAt(0).toUpperCase()
                                color: Appearance.colors.text
                                font.family: Appearance.fontFamily
                                font.pixelSize: Tokens.typographyBodySize
                                font.weight: Tokens.typographyTitleWeight
                            }
                        }

                        Column {
                            width: parent.width - Tokens.agentUsageBadgeSize - Tokens.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Tokens.spacingXs

                            Label {
                                width: parent.width
                                text: lineRow.modelData.providerName
                                font.weight: Tokens.typographyTitleWeight
                            }

                            Caption {
                                width: parent.width
                                visible: text !== ""
                                text: lineRow.meta
                            }
                        }
                    }

                    Repeater {
                        model: lineRow.modelData.limits

                        delegate: Column {
                            id: limitRow
                            required property var modelData

                            readonly property var info: Logic.limitValue(limitRow.modelData, root.nowMs)
                            readonly property string label: limitRow.info && limitRow.info.label !== "" ? limitRow.info.label : qsTr("Limit")
                            readonly property string reset: Logic.resetText(limitRow.modelData, root.nowMs)

                            width: lineRow.width
                            spacing: Tokens.spacingXs

                            Row {
                                width: parent.width
                                spacing: Tokens.spacingSm

                                Label {
                                    width: parent.width - percent.width - Tokens.spacingSm
                                    text: limitRow.label
                                }

                                Caption {
                                    id: percent
                                    text: qsTr("%1%").arg(Math.round((limitRow.info ? limitRow.info.percent : 0) * 100))
                                    font.features: {
                                        "tnum": 1
                                    }
                                }
                            }

                            ProgressBar {
                                width: parent.width
                                from: 0
                                to: 1
                                value: limitRow.info ? limitRow.info.percent : 0
                                accessibleName: qsTr("%1: %2%").arg(limitRow.label).arg(Math.round((limitRow.info ? limitRow.info.percent : 0) * 100))
                            }

                            Caption {
                                width: parent.width
                                visible: text !== ""
                                text: limitRow.reset
                                font.features: {
                                    "tnum": 1
                                }
                            }
                        }
                    }

                    Label {
                        width: parent.width
                        visible: lineRow.balance !== null
                        text: Logic.balanceText(lineRow.balance)
                    }

                    Column {
                        width: parent.width
                        spacing: Tokens.spacingXs
                        visible: lineRow.spend !== null

                        ProgressBar {
                            width: parent.width
                            visible: lineRow.spend !== null && lineRow.spend.cap > 0
                            from: 0
                            to: 1
                            value: lineRow.spend !== null && lineRow.spend.cap > 0 ? Math.min(1, lineRow.spend.amount / lineRow.spend.cap) : 0
                            accessibleName: Logic.spendText(lineRow.spend)
                        }

                        Caption {
                            width: parent.width
                            text: Logic.spendText(lineRow.spend)
                        }
                    }

                    Caption {
                        width: parent.width
                        visible: text !== ""
                        text: lineRow.note
                        wrapMode: Text.Wrap
                    }
                }
            }

            Caption {
                width: parent.width
                text: AgentUsage.busy ? qsTr("Updating…") : Logic.updatedText(AgentUsage.updatedAtMs, root.nowMs)
                font.features: {
                    "tnum": 1
                }
            }
        }
    }
}
