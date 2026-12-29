pragma ComponentBehavior: Bound
import qs.services
import QtQuick
import Quickshell
import "Callees.js" as Logic

// Who can be called, as results (Callees.js; ADR-0111, docs/specs/connect.md). The contacts stay in Grassfield Connect: it is given the words, and
// answers with five people at most. Nothing is asked without a phone whose calls come here.
Scope {
    id: root

    // Search is open, and shows commands.
    required property bool on
    // Somebody was found, or a phone came or went: the rows are made again.
    signal changed

    readonly property bool here: root.on && Connect.callers.length > 0
    readonly property var callers: Connect.callers
    readonly property var words: ({call: qsTr("Call %1", "a result of Search that places a phone call; %1 is a person's name or a number")})
    property var people: []
    // The words `people` answers to, or is about to.
    property string looked: ""

    onHereChanged: {
        root.people = [];
        root.looked = "";
    }
    onCallersChanged: if (root.on)
        root.changed()

    // The rows for what is typed. `sum`: it is a calculation, not a number.
    function rows(query: string, sum: bool): var {
        const want = Logic.asked(query);
        if (!root.here || want.words.length < 2 || sum && !want.call)
            return [];
        if (want.words !== root.looked) {
            root.looked = want.words;
            Connect.people(want.words, found => {
                if (root.looked !== want.words)
                    return;
                const same = JSON.stringify(found) === JSON.stringify(root.people);
                root.people = found;
                if (!same)
                    root.changed();
            });
        }
        return Logic.rows(want, root.people.filter(p => Logic.still(p, want.words)), root.callers, root.words);
    }
}
