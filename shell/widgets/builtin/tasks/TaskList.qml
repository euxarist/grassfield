pragma ComponentBehavior: Bound
import qs.widgets
import qs.services
import QtQuick
import Quickshell
import Grassfield.Ui

// The Tasks widget (docs/specs/widgets.md; cahier des charges R-6.19.9): the tasks to do, a box to say one is done, and + to add one. Small: how
// many are left and the first of them; a click opens the list. Medium and large: as many as the tile holds, then how many more, which opens the
// list too.
WidgetBase {
    id: root

    readonly property bool acts: !root.preview
    readonly property int count: Tasks.open.length
    // What fits: the tasks to do, then the last ones done.
    readonly property int room: Math.max(1, Math.floor((root.height - root.padding - rows.y) / Tokens.menuItemHeight))
    readonly property bool more: Tasks.ordered.length > root.room
    readonly property var shown: Tasks.ordered.slice(0, root.more ? root.room - 1 : root.room).map(t => t.id)
    readonly property string countText: root.count === 0 ? qsTranslate("Tasks", "Nothing to do") : root.count === 1 ? qsTranslate("Tasks", "1 task to do") : qsTranslate("Tasks", "%1 tasks to do").arg(root.count)

    // The whole of a small tile leads to the list.
    opens: root.isSmall
    opensByKey: true
    onOpenRequested: root.editorRequested("tasks", "", root.padding, root.padding)

    Accessible.role: Accessible.Grouping
    Accessible.name: root.countText + (root.isSmall && root.count > 0 ? ", " + Tasks.open[0].text : "")

    Column {
        visible: root.isSmall
        x: root.padding
        y: root.padding
        width: root.width - 2 * root.padding

        WidgetLabel {
            width: parent.width
            text: qsTranslate("Tasks", "To do")
            color: Appearance.colors.accentGlass
            size: Tokens.typographyHeadlineSize
            font.weight: Tokens.typographyTitleWeight
        }

        WidgetLabel {
            objectName: "tasksCount"
            width: parent.width
            text: String(root.count)
            size: Tokens.widgetBigSize
            font.features: {"tnum": 1}
        }
    }

    WidgetLabel {
        visible: root.isSmall
        x: root.padding
        y: root.height - root.padding - height
        width: root.width - 2 * root.padding
        text: root.count > 0 ? Tasks.open[0].text : qsTranslate("Tasks", "Nothing to do")
        size: Tokens.typographyCalloutSize
        color: Appearance.colors.textSecondary
        wrapMode: Text.WordWrap
        maximumLineCount: 2
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyCalloutLineHeight
    }

    Item {
        id: head
        visible: !root.isSmall
        x: root.padding
        y: Tokens.spacingMd
        width: root.width - 2 * root.padding
        height: add.height

        WidgetLabel {
            anchors.verticalCenter: parent.verticalCenter
            width: add.x - Tokens.spacingSm
            text: root.count === 0 ? qsTranslate("Tasks", "Tasks") : root.countText
            font.weight: Tokens.typographyTitleWeight
        }

        ToolButton {
            id: add
            objectName: "tasksAdd"
            anchors.right: parent.right
            compact: true
            capsule: true
            dimsWithWindow: false
            enabled: root.acts && !Tasks.full
            iconName: "plus"
            accessibleName: qsTranslate("Tasks", "Add a task")
            onClicked: {
                const p = add.mapToItem(root, 0, add.height);
                root.editorRequested("task", {task: 0, day: ""}, p.x, p.y);
            }
        }
    }

    Column {
        id: rows
        visible: !root.isSmall
        x: root.padding
        y: head.y + head.height + Tokens.spacingXs
        width: root.width - 2 * root.padding

        Repeater {
            model: ScriptModel {
                values: root.isSmall ? [] : root.shown
            }

            TaskRow {
                id: row

                required property int modelData

                width: rows.width
                task: modelData
                acts: root.acts
                onOpened: {
                    const p = row.mapToItem(root, 0, row.height);
                    root.editorRequested("task", {task: modelData, day: ""}, p.x, p.y);
                }
            }
        }

        Item {
            id: rest
            visible: root.more
            width: rows.width
            height: Tokens.menuItemHeight

            WidgetLabel {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                readonly property int number: Tasks.ordered.length - root.shown.length
                text: qsTranslate("Tasks", "%1 more…", "tasks that do not fit").arg(number)
                color: Appearance.colors.textSecondary
                size: Tokens.typographyCalloutSize
                Accessible.ignored: true
            }

            MouseArea {
                anchors.fill: parent
                enabled: root.acts
                Accessible.role: Accessible.Button  // button-ok: the line that opens the whole list
                Accessible.name: qsTranslate("Tasks", "Show every task")
                Accessible.onPressAction: root.editorRequested("tasks", "", rest.x + root.padding, rest.y + rows.y)
                onClicked: root.editorRequested("tasks", "", rest.x + root.padding, rest.y + rows.y)
            }
        }
    }

    WidgetLabel {
        visible: !root.isSmall && Tasks.ordered.length === 0
        x: root.padding
        y: rows.y
        width: root.width - 2 * root.padding
        height: root.height - y - root.padding
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
        text: qsTranslate("Tasks", "Nothing to do")
        color: Appearance.colors.textSecondary
    }
}
