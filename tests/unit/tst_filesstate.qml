pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import "../../apps/files/qml"

// What a view of Files says when it has no item (apps/files/qml/FolderState.qml): an empty folder, a search that found nothing, a
// search that asks for nothing yet (New Smart Folder: A5-37), and one of the contents of documents without the index it needs, which
// is offered there (A11-22).
TestCase {
    id: test
    name: "FilesState"
    when: windowShown
    width: 500
    height: 400
    visible: true

    QtObject {
        id: fakeIndex
        property bool busy: false
        property bool reading: false
        property string problem: ""
        property int turnedOn: 0
        signal changed
        function turnOn(): void {
            fakeIndex.turnedOn++;
        }
    }

    QtObject {
        id: fakeModel
        property string error: ""
        property bool isFileSearch: false
        property bool searchBlank: false
        property bool searchContentsUnavailable: false
        property bool searchIndexHelps: false
        property string searchLack: ""
        property int reloaded: 0
        function reload(): void {
            fakeModel.reloaded++;
        }
    }

    Component {
        id: stateComponent
        FolderState {
            width: 500
            height: 400
            tab: ({searchText: "", app: {documentIndex: fakeIndex}})
            model: fakeModel
        }
    }

    function init(): void {
        fakeIndex.busy = false;
        fakeIndex.reading = false;
        fakeIndex.problem = "";
        fakeIndex.turnedOn = 0;
        fakeModel.isFileSearch = false;
        fakeModel.searchBlank = false;
        fakeModel.searchContentsUnavailable = false;
        fakeModel.searchIndexHelps = false;
        fakeModel.searchLack = "";
        fakeModel.reloaded = 0;
    }

    function test_whatIsSaid(): void {
        const state = createTemporaryObject(stateComponent, test);
        compare(state.text, "This folder is empty.");
        compare(state.actionText, "");
        fakeModel.isFileSearch = true;
        compare(state.text, "No results");
        compare(state.detail, "");
        fakeModel.searchBlank = true;
        compare(state.text, "What are you looking for?");
        compare(state.detail, "Type a word, or choose a rule above.");
        compare(state.actionText, "");
        // Answered, but not from everywhere: what it lacks is under No results.
        fakeModel.searchBlank = false;
        fakeModel.searchLack = "The search stopped before the end.";
        compare(state.text, "No results");
        compare(state.detail, fakeModel.searchLack);
    }

    function test_theIndexIsOfferedWhereItIsMissing(): void {
        const state = createTemporaryObject(stateComponent, test);
        fakeModel.isFileSearch = true;
        fakeModel.searchContentsUnavailable = true;
        compare(state.actionText, "Turn On Document Search…");
        state.actionTriggered();
        compare(fakeIndex.turnedOn, 1);
        fakeIndex.busy = true;
        compare(state.text, "Turning on document search…");
        compare(state.actionText, "", "one installation at a time");
        fakeIndex.busy = false;
        fakeIndex.problem = "The password was not accepted.";
        compare(state.detail, fakeIndex.problem);
        compare(state.actionText, "Turn On Document Search…", "again");
        fakeIndex.problem = "";
        fakeIndex.reading = true;
        fakeIndex.changed();
        compare(fakeModel.reloaded, 1, "the same search again");
        fakeModel.searchContentsUnavailable = false;
        compare(state.text, "No results");
        compare(state.detail, "Your documents are being read for the first time. Search again in a few minutes.");
    }

    // Without the index a search in a folder read its text files: what it did not read is said, and the index is offered there too.
    function test_theIndexIsOfferedWhereItWouldReadMore(): void {
        const state = createTemporaryObject(stateComponent, test);
        fakeModel.isFileSearch = true;
        fakeModel.searchIndexHelps = true;
        fakeModel.searchLack = "Only text files were read.";
        compare(state.text, "No results");
        compare(state.detail, "Only text files were read.");
        compare(state.actionText, "Turn On Document Search…");
        fakeModel.searchContentsUnavailable = true;
        fakeModel.searchLack = "Until then, text files can be searched in a folder.";
        verify(state.detail.endsWith("nothing is sent. Until then, text files can be searched in a folder."), state.detail);
    }
}
