pragma ComponentBehavior: Bound
import QtQuick

// The popover a widget asked for (WidgetBase.editorRequested) or its menu (Edit Location…), one at a time: the hosts, the desktop and the
// Feed, place it, give it the keyboard and a blur region of its shape (`surface`). A task opened from the list takes the list's place.
FocusScope {
    id: root

    // {kind, subject}: "location"; "task", {task, day}; "tasks"; "day", a day.
    required property var edit
    property var shown: root.edit

    signal closed

    readonly property Item surface: loader

    width: loader.width
    height: loader.height

    Loader {
        id: loader
        focus: true
        sourceComponent: root.shown.kind === "location" ? location : root.shown.kind === "task" ? task : list
        onLoaded: (loader.item as Item).forceActiveFocus()
    }

    Component {
        id: location

        LocationEditor {
            onClosed: root.closed()
        }
    }

    Component {
        id: task

        TaskEditor {
            subject: root.shown.subject
            onClosed: root.closed()
        }
    }

    Component {
        id: list

        TaskSheet {
            day: root.shown.kind === "day" ? root.shown.subject : ""
            onClosed: root.closed()
            onTaskRequested: id => root.shown = {kind: "task", subject: {task: id, day: ""}}
        }
    }
}
