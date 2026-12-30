import QtQuick
import QtTest
import "../../shell/services/Quitting.js" as Quitting

// Quit of an application with several windows asks first (shell/services/Quitting.js), whichever way it is asked for. The callers need
// Quickshell: they are read from their sources.
TestCase {
    name: "Quitting"

    function source(path) {
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl("../../" + path), false);
        xhr.send();
        verify(xhr.responseText.length > 0, path);
        return xhr.responseText.replace(/\/\/.*$/gm, "");
    }

    function test_onlySeveralWindowsAsk() {
        verify(!Quitting.asks(0));
        verify(!Quitting.asks(1));
        verify(Quitting.asks(2));
    }

    function test_aPanelGoesWithTheWindowThatOpenedIt() {
        const main = {}, panel = {}, second = {}, elsewhere = {};
        const ownerOf = w => w === panel ? main : w;
        compare(Quitting.counted([main], ownerOf).length, 1);
        compare(Quitting.counted([main, panel], ownerOf).length, 1);
        compare(Quitting.counted([main, panel, second], ownerOf).length, 2);
        compare(Quitting.counted([main, second], w => w === second ? elsewhere : w).length, 2, "an opener that is not asked to close hides nothing");
    }

    function test_theQuestionNamesAFewWindows() {
        const windows = ["One", "", "Three", "Four", "Five"].map(t => ({title: t}));
        compare(Quitting.named(windows.slice(0, 3), 3, "App").titles, ["One", "App", "Three"]);
        compare(Quitting.named(windows.slice(0, 3), 3, "App").more, 0);
        compare(Quitting.named(windows, 3, "App").titles.length, 3);
        compare(Quitting.named(windows, 3, "App").more, 2);
    }

    function test_aWindowClosedMeanwhileIsLeftAlone() {
        const a = {}, b = {}, later = {};
        compare(Quitting.remaining([a, b], [b, later]).length, 1);
        verify(Quitting.remaining([a, b], [b, later])[0] === b);
        compare(Quitting.remaining([null, a], [a]).length, 1);
        compare(Quitting.remaining([a], []).length, 0);
    }

    function test_everyQuitGoesThroughTheQuestion() {
        verify(/function quit\(\): void \{[^}]*Power\.quitApp\(root\.toplevelsFor\(root\.focusedAppId\)\)/.test(source("shell/platform/Compositor.qml")), "Super+Q");
        verify(/case "quit":\s*if \(Power\.quitApp\(Compositor\.toplevelsFor\(appId\), Popups\.screenName\)\)\s*return;/.test(source("shell/menubar/AppMenus.qml")), "the app menu");
        verify(/case "quit":\s*Power\.quitApp\(data\.windows, screen\);/.test(source("shell/overlay/DockMenu.qml")), "the Dock's menu");
        verify(/if \(Power\.quitApp\(app\.windows, screenName\)\)\s*cancel\(\);/.test(source("shell/switcher/Switcher.qml")), "the switcher");
        verify(/case "quitapp":[^}]*Quitting\.remaining\(args\.windows,/.test(source("shell/services/Power.qml")), "the answer closes what is open still");
    }
}
