pragma ComponentBehavior: Bound
import qs.services
import QtQuick
import Grassfield.Ui

// A task, new or not (docs/specs/tasks.md): its words, its day, whether it comes first. A day may be typed at the end of the words ("tomorrow",
// "Friday"): the choice under them follows. Return or the button saves; Esc or a click outside leaves everything as it was. A popover where
// the click was, as Edit Location…'s; the host gives it the keyboard and a blur region of its shape.
FocusScope {
    id: root

    // {task: its number, 0 for a new one, day: the day proposed for a new one}.
    required property var subject
    signal closed

    readonly property Item surface: glass
    readonly property var item: root.subject.task > 0 ? Tasks.find(root.subject.task) : null
    property string chosenDay: root.item !== null ? root.item.day : root.subject.day ?? ""
    readonly property var read: Tasks.read(field.text)
    readonly property string day: root.read !== null && root.read.day !== "" ? root.read.day : root.chosenDay

    width: Tokens.widgetEditorWidth
    height: column.implicitHeight + 2 * Tokens.spacingMd
    Accessible.role: Accessible.Dialog
    Accessible.name: root.item !== null ? qsTranslate("Tasks", "Task") : qsTranslate("Tasks", "New Task")
    Keys.onEscapePressed: root.closed()

    function save(): void {
        if (root.read === null)
            return;
        const asked = {text: root.read.text, day: root.day, first: root.read.first || first.checked};
        if (root.item !== null)
            Tasks.change(root.item.id, asked);
        else
            Tasks.add(asked);
        root.closed();
    }

    Popover {
        id: glass
        objectName: "taskPopover"
        anchors.fill: parent
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
    }

    Column {
        id: column
        x: Tokens.spacingMd
        y: Tokens.spacingMd
        width: root.width - 2 * Tokens.spacingMd
        spacing: Tokens.spacingSm

        WidgetLabel {
            width: parent.width
            text: root.Accessible.name
            font.weight: Tokens.typographyTitleWeight
        }

        TextField {
            id: field
            objectName: "taskField"
            width: parent.width
            focus: true
            text: root.item !== null ? root.item.text : ""
            placeholderText: qsTranslate("Tasks", "Call Ewa tomorrow")
            accessibleName: qsTranslate("Tasks", "What to do")
            maximumLength: Tasks.maxChars
            onAccepted: root.save()
            Component.onCompleted: selectAll()
        }

        SegmentedControl {
            id: days
            objectName: "taskDays"
            width: parent.width
            fill: true
            accessibleName: qsTranslate("Tasks", "Day")
            // The day it has or that was typed, when it is neither today nor tomorrow, is a choice of its own.
            model: {
                const usual = [{id: "", text: qsTranslate("Tasks", "No day")}, {id: Tasks.today, text: Tasks.dayText(Tasks.today)}, {id: Tasks.tomorrow, text: Tasks.dayText(Tasks.tomorrow)}];
                return usual.some(d => d.id === root.day) ? usual : usual.concat([{id: root.day, text: Tasks.dayText(root.day)}]);
            }
            value: root.day
            onPicked: id => {
                // What was typed gives way to the choice.
                if (root.read !== null && root.read.day !== "")
                    field.text = root.read.text;
                root.chosenDay = id;
            }
        }

        CheckBox {
            id: first
            objectName: "taskFirst"
            text: qsTranslate("Tasks", "Comes first")
            checked: root.item !== null && root.item.first
        }

        Item {
            width: parent.width
            height: buttons.height

            Button {
                visible: root.item !== null
                push: true
                text: qsTranslate("Tasks", "Delete")
                Accessible.name: qsTranslate("Tasks", "Delete this task")
                onClicked: {
                    Tasks.remove(root.item.id);
                    root.closed();
                }
            }

            Row {
                id: buttons
                anchors.right: parent.right
                spacing: Tokens.spacingSm

                Button {
                    push: true
                    text: qsTranslate("Tasks", "Cancel")
                    onClicked: root.closed()
                }

                Button {
                    objectName: "taskSave"
                    push: true
                    primary: true
                    enabled: root.read !== null && (root.item !== null || !Tasks.full)
                    text: root.item !== null ? qsTranslate("Tasks", "Done") : qsTranslate("Tasks", "Add")
                    onClicked: root.save()
                }
            }
        }
    }
}
