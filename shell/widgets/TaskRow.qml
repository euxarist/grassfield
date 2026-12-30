import qs.services
import QtQuick
import Grassfield.Ui

// One task (docs/specs/tasks.md): its box, its words, and its day when it has one. The box says it is done or to do; the words open it
// (`opened`). A task that comes first has a flag, one that is late has "Late" before its day: never colour alone.
Item {
    id: root

    // Its number: a row is not made again when what it says changes, so that the keyboard stays on it.
    required property int task
    readonly property var item: Tasks.find(root.task)
    readonly property bool done: root.item !== null && root.item.done > 0
    readonly property bool late: root.item !== null && Tasks.late(root.item)
    // A list of one day does not repeat it.
    property bool showDay: true
    property bool acts: true
    readonly property string words: root.item !== null ? root.item.text : ""
    readonly property string when: root.item === null || root.done || !root.showDay ? "" : root.late ? qsTranslate("Tasks", "Late, %1", "a task; its day").arg(Tasks.dayText(root.item.day)) : Tasks.dayText(root.item.day)

    signal opened

    implicitHeight: Tokens.menuItemHeight
    Accessible.role: Accessible.ListItem
    Accessible.name: [root.words, root.when, root.item !== null && root.item.first ? qsTranslate("Tasks", "comes first") : "", root.done ? qsTranslate("Tasks", "done") : ""].filter(w => w !== "").join(", ")

    CheckBox {
        id: box
        anchors.verticalCenter: parent.verticalCenter
        enabled: root.acts
        checked: root.done
        accessibleName: qsTranslate("Tasks", "Done: %1", "a check box; a task").arg(root.words)
        onToggled: {
            Tasks.toggle(root.task);
            box.checked = Qt.binding(() => root.done);
        }
    }

    Icon {
        id: flag
        visible: root.item !== null && root.item.first && !root.done
        anchors.verticalCenter: parent.verticalCenter
        x: box.width + Tokens.spacingXs
        size: Tokens.typographyBodySize
        name: "flag"
        color: Appearance.colors.accentGlass
    }

    WidgetLabel {
        id: label
        anchors.verticalCenter: parent.verticalCenter
        x: flag.visible ? flag.x + flag.width + Tokens.spacingXs : box.width + Tokens.spacingXs
        width: Math.max(0, (day.text !== "" ? day.x - Tokens.spacingSm : root.width) - x)
        text: root.words
        color: root.done ? Appearance.colors.textSecondary : Appearance.colors.text
        font.strikeout: root.done
        Accessible.ignored: true
    }

    WidgetLabel {
        id: day
        anchors.verticalCenter: parent.verticalCenter
        x: root.width - width
        width: Math.min(implicitWidth, root.width / 2)
        text: root.when
        size: Tokens.typographyCaptionSize
        color: root.late ? Appearance.colors.danger : Appearance.colors.textSecondary
        Accessible.ignored: true
    }

    MouseArea {
        x: label.x
        width: root.width - x
        height: root.height
        enabled: root.acts
        Accessible.role: Accessible.Button  // button-ok: the words of the task, which open it
        Accessible.name: qsTranslate("Tasks", "Edit %1", "a task").arg(root.words)
        Accessible.onPressAction: root.opened()
        onClicked: root.opened()
    }
}
