import qs.services
import QtQuick
import Grassfield.Ui

// One event of the agenda (docs/specs/agenda.md): its hours, its title, and Join while its meeting can be joined.
Item {
    id: root

    required property var event
    property bool acts: true
    readonly property string hours: Agenda.hoursText(root.event)
    readonly property string title: Agenda.titleOf(root.event)
    readonly property bool joins: root.acts && Agenda.joinable(root.event)
    // It is over: said by the lighter ink, and to a screen reader by the word.
    readonly property bool over: !root.event.allDay && root.event.end <= Agenda.now

    implicitHeight: Math.max(Tokens.menuItemHeight, words.implicitHeight)
    Accessible.role: Accessible.ListItem
    Accessible.name: [root.hours, root.title, root.event.place, root.over ? qsTranslate("Agenda", "over") : ""].filter(w => w !== "").join(", ")

    Rectangle {
        id: mark
        width: Tokens.windowActiveLineHeight
        height: words.height
        radius: width / 2
        color: root.over ? Appearance.withAlpha(Appearance.colors.fill, Tokens.materialFillOpacity) : Appearance.colors.accentLine
        anchors.verticalCenter: parent.verticalCenter
    }

    Column {
        id: words
        anchors.verticalCenter: parent.verticalCenter
        x: mark.width + Tokens.spacingSm
        width: (join.visible ? join.x - Tokens.spacingSm : root.width) - x

        WidgetLabel {
            width: parent.width
            text: root.title
            color: root.over ? Appearance.colors.textSecondary : Appearance.colors.text
            Accessible.ignored: true
        }

        WidgetLabel {
            width: parent.width
            text: root.event.place !== "" && root.event.link === "" ? qsTranslate("Agenda", "%1, %2", "the hours of an event; its place").arg(root.hours).arg(root.event.place) : root.hours
            size: Tokens.typographyCaptionSize
            font.features: {"tnum": 1}
            color: Appearance.colors.textSecondary
            Accessible.ignored: true
        }
    }

    Button {
        id: join
        objectName: "eventJoin"
        visible: root.joins
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        push: true
        text: qsTranslate("Agenda", "Join", "a meeting")
        Accessible.name: qsTranslate("Agenda", "Join %1", "a meeting").arg(root.title)
        onClicked: Agenda.join(root.event)
    }
}
