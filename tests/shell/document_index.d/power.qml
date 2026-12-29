import QtQuick
import Quickshell
import qs.services

// The real Battery service on the test's own system bus (tests/shell/document_index.sh): what it runs when the power source changes.
ShellRoot {
    Component.onCompleted: {
        Battery.indexCommand = ["touch", Quickshell.env("GF_TOLD")];
        console.info("document-index: ready");
    }
}
