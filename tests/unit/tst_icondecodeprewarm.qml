import QtQuick
import QtTest
import Grassfield.Ui

// UI audit of 2026-12-12, M8: the icons of the first opening of Apps, the Switcher and Search are decoded ahead, after the session
// is usable, one at a time, capped per panel; an icon made afterwards with the same request finds its picture decoded.
TestCase {
    id: testCase
    name: "IconDecodePrewarm"
    when: windowShown
    width: 200
    height: 200

    readonly property string appsDir: Qt.resolvedUrl("../../branding/icons/apps/")
    readonly property var names: ["org.grassfield.Activity.svg", "org.grassfield.Apps.svg", "org.grassfield.Files.svg"]

    function src(i: int): string {
        return String(testCase.appsDir + testCase.names[i]);
    }

    Component {
        id: prewarmComponent

        IconDecodePrewarm {}
    }

    Component {
        id: iconComponent

        TintedIcon {
            asynchronous: true
        }
    }

    function test_planCapsAndSizesPerPanel() {
        const p = createTemporaryObject(prewarmComponent, testCase);
        const many = [];
        for (let i = 0; i < Tokens.iconModeDecodeApps + 5; i++)
            many.push("file:///icon-" + i + ".svg");
        const plan = p.plan([src(0), src(0), ""], [src(0)], many);
        compare(plan[0].source, src(0));
        compare(plan[0].size, Tokens.switcherIconSize, "the Switcher's first, at its size");
        compare(plan[0].oversample, p.tintedOversample);
        compare(plan[1].size, Tokens.searchRowIconSize, "the same file at Search's size is another request");
        compare(plan[1].oversample, Tokens.searchIconOversample);
        compare(plan.filter(e => e.size === Tokens.switcherIconSize).length, 1, "deduplicated, empty sources dropped");
        compare(plan.filter(e => e.size === Tokens.launcherIconSize).length, Tokens.iconModeDecodeApps, "the Apps share capped");
        compare(plan.length, 2 + Tokens.iconModeDecodeApps);
        const caps = p.plan(many, many, []);
        compare(caps.length, Tokens.iconModeDecodeSwitcher + Tokens.iconModeDecodeSearch);
        verify(Tokens.iconModeDecodeApps + Tokens.iconModeDecodeSwitcher + Tokens.iconModeDecodeSearch <= 64, "bounded (gate P2)");
    }

    function test_nothingBeforeTheSessionIsUsable() {
        const p = createTemporaryObject(prewarmComponent, testCase, {appsSources: [src(0), src(1)]});
        wait(Tokens.iconModeDecodeDelayMs + 4 * Tokens.iconModePrewarmGapMs);
        compare(p.requested, 0, "not before ready");
        p.ready = true;
        wait(Tokens.iconModeDecodeDelayMs / 2);
        compare(p.requested, 0, "not before the delay after ready");
        tryCompare(p, "requested", 2, Tokens.iconModeDecodeDelayMs + 2000);
        tryCompare(p, "decoded", 2, 3000);
    }

    function test_aLaterIconFindsItsPictureDecoded() {
        const p = createTemporaryObject(prewarmComponent, testCase, {appsSources: [src(2)], ready: true});
        tryCompare(p, "decoded", 1, Tokens.iconModeDecodeDelayMs + 3000);
        // The Apps cell's request: the same source at launcher.iconSize, decoded at TintedIcon's oversample.
        const icon = createTemporaryObject(iconComponent, testCase, {size: Tokens.launcherIconSize, source: src(2)});
        compare(icon.status, Image.Ready, "ready in the turn it is made: Qt's image cache held the decoded picture");
        // The control: a request the prewarm did not make (another size) is still decoding when it is made, then loads on its own.
        const other = createTemporaryObject(iconComponent, testCase, {size: Tokens.switcherIconSize, source: src(1)});
        compare(other.status, Image.Loading, "not decoded ahead: it waits for its decode");
        tryCompare(other, "status", Image.Ready, 3000);
    }
}
