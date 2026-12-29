pragma ComponentBehavior: Bound
import qs.agent
import qs.services
import QtQuick
import Grassfield.Ui

// The request before an agent's first change (ADR-0094 D-5, docs/specs/act.md section 3), popup kind "agentRequest": what will happen, in the
// words of the command, who asks, by its own word, and three answers. Don't Allow is the default, and what Esc, another popup in its place, a
// click outside and 30 s without an answer mean (Agreement.qml). Return and Space press the button that has the focus: Don't Allow, until
// the person moves it. What was typed for another window answers nothing and leaves the focus there (AnswerGuard).
Dialog {
    id: root

    // Kept through the fade, when the request itself is over.
    property var asked: null
    readonly property bool listOnly: root.asked !== null && root.asked.step === null

    AnswerGuard {
        id: guard
        onStrayed: deny.forceActiveFocus(Qt.OtherFocusReason)
    }

    component Choice: Button {
        id: choice

        required property string answer
        required property Item next
        required property Item previous

        function move(event: var, to: Item): void {
            if (!guard.refuses(event))
                to.forceActiveFocus(Qt.TabFocusReason);
            event.accepted = true;
        }

        Keys.onTabPressed: event => choice.move(event, choice.next)
        Keys.onBacktabPressed: event => choice.move(event, choice.previous)
        onClicked: {
            if (choice.answer === "no" ? !guard.early() : guard.answers())
                Agreement.answer(choice.answer);
        }
    }

    icon: "wrench"
    title: root.asked !== null ? root.asked.title : ""
    message: root.asked === null ? "" : (root.listOnly ? qsTr("%1 asks for this list: the app and the display of each window, never its title.") : qsTr("%1 asks for this change.")).arg(Agreement.who(root.asked.channel.name)) + "\n\n" + qsTr("Allowed until it closes, which can be days, it can also list your windows, move or minimize them, and change the appearance, the sound, the media, Calm and Night Light, without asking again.")

    Component.onCompleted: root.asked = Agreement.current === null ? null : {
        title: Agreement.current.title,
        step: Agreement.current.step,
        channel: {
            name: Agreement.current.channel.name
        }
    }
    onRejected: Agreement.answer("no")
    Keys.onPressed: event => guard.refuses(event)

    // The last is the default, on top when they are stacked.
    buttons: [
        Choice {
            id: session
            answer: "session"
            text: qsTr("Allow Until It Closes")
            next: deny
            previous: once
        },
        Choice {
            id: once
            answer: "once"
            text: qsTr("Allow Once")
            next: session
            previous: deny
        },
        Choice {
            id: deny
            answer: "no"
            text: qsTr("Don’t Allow")
            primary: true
            focus: true
            next: once
            previous: session
        }
    ]
}
