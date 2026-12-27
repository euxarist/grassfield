import QtQuick
import QtTest

// Search, Apps and Overview are built on their first use and go some seconds after their last (ADR-0056). Meanwhile shell.qml answers for them: a
// function of theirs that it does not know fails with "Function not found", as Settings > Search did for its models and services.
TestCase {
    name: "DeferredIpc"

    function text(path) {
        const read = new XMLHttpRequest();
        read.open("GET", Qt.resolvedUrl("../../shell/" + path), false);
        read.send();
        verify(read.responseText !== "", path);
        return read.responseText;
    }

    // The signatures of the handler of `target` in the source `text`.
    function functions(text, target) {
        const at = text.search(new RegExp("^    IpcHandler \\{\\n        target: \"" + target + "\"$", "m"));
        verify(at > 0, target);
        const body = text.slice(at, text.indexOf("\n    }", at));
        return (body.match(/^        function .*(?= \{$)/gm) ?? []).map(f => f.trim()).sort();
    }

    function test_sameFunctions_data() {
        return [
            {tag: "search", file: "search/Search.qml"},
            {tag: "apps", file: "apps/AppsController.qml"},
            {tag: "overview", file: "overview/Overview.qml"}
        ];
    }

    function test_sameFunctions(data) {
        const own = functions(text(data.file), data.tag);
        verify(own.length > 3, own);
        compare(functions(text("shell.qml"), data.tag), own);
    }
}
