import QtQuick
import QtTest
import Grassfield.Ui

// The one popover (docs/design-system.md section 12.10; UI audit of 2026-12-09, T4): the panel Mist at the menu's elevation, the
// floating corner, an optional 19 x 13 tail on one edge pointing at what opened it, kept clear of the corners and filled with the
// body's own Mist.
TestCase {
    id: tc
    name: "Popover"
    width: 400
    height: 400
    visible: true
    when: windowShown

    Popover {
        id: pop
        x: 100
        y: 100
        width: 200
        height: 120

        Text {
            id: label
            text: "Now Playing"
        }
    }

    function init() {
        pop.tailEdge = "none";
        pop.tailAt = Qt.binding(() => (pop.tailEdge === "left" || pop.tailEdge === "right" ? pop.height : pop.width) / 2);
    }

    function test_theForm() {
        compare(pop.radius, Tokens.radiusPopover, "the floating corner");
        compare(Tokens.radiusPopover, Tokens.radiusPanel);
        compare(pop.body.mistClass, "panel", "the panel class");
        compare(pop.body.elevation, "menu", "the menu's elevation");
        compare(pop.body.radius, Tokens.radiusPopover);
        compare(pop.body.width, pop.width);
        compare(pop.body.height, pop.height);
        verify(!pop.tail.visible, "no tail unless asked");
        compare(Tokens.popoverTailWidth, 19);
        compare(Tokens.popoverTailHeight, 13);
        compare(Tokens.dockMenuTailWidth, Tokens.popoverTailWidth, "the Dock menu's tail is this one");
    }

    function test_theContentIsAbove() {
        compare(label.parent.parent, pop, "the content goes in the popover's own layer");
        verify(label.parent.z >= pop.body.z);
        compare(label.parent.width, pop.width);
    }

    function test_aTailOnTop() {
        pop.tailEdge = "top";
        verify(pop.tail.visible);
        compare(pop.tail.width, Tokens.popoverTailWidth);
        compare(pop.tail.height, Tokens.popoverTailHeight + pop.seam, "it overlaps the body by one device pixel");
        compare(pop.tail.y, -Tokens.popoverTailHeight);
        // Within half a device pixel: the tail is placed on the device grid (PixelGrid, ADR-0073), so a tail of odd width centres
        // on the nearest pixel edge.
        fuzzyCompare(pop.tail.x + pop.tail.width / 2, pop.width / 2, 0.5 / pop.pixelRatio, "centred by default");
        verify(PixelGrid.onGrid(pop.tail.x, pop.pixelRatio), "on the device grid");
        pop.tailAt = 60;
        fuzzyCompare(pop.tail.x + pop.tail.width / 2, 60, 0.5 / pop.pixelRatio, "at the anchor");
    }

    function test_theTailStaysClearOfTheCorners() {
        pop.tailEdge = "bottom";
        pop.tailAt = 0;
        compare(pop.tail.x, pop.radius, "never on the curve at the start");
        pop.tailAt = pop.width;
        compare(pop.tail.x + pop.tail.width, pop.width - pop.radius, "nor at the end");
        compare(pop.tail.y, pop.height - pop.seam);
    }

    function test_aTailOnASide() {
        pop.tailEdge = "left";
        compare(pop.tail.width, Tokens.popoverTailHeight + pop.seam);
        compare(pop.tail.height, Tokens.popoverTailWidth);
        compare(pop.tail.x, -Tokens.popoverTailHeight);
        fuzzyCompare(pop.tail.y + pop.tail.height / 2, pop.height / 2, 0.5 / pop.pixelRatio);
        pop.tailEdge = "right";
        compare(pop.tail.x, pop.width - pop.seam);
    }

    // Every surface that floats a popover draws this one (UI audit of 2026-12-12, K6: seven drew their own, four at the menu's
    // corner without a tail): no Material and no menu corner of their own; those opened from an item point their tail at it.
    function source(path) {
        const xhr = new XMLHttpRequest();
        xhr.open("GET", Qt.resolvedUrl("../../" + path), false);
        xhr.send();
        verify(xhr.responseText.length > 0, path);
        return xhr.responseText.replace(/\/\/.*$/gm, "");
    }

    function test_thePopoversAreThePopover_data() {
        return [
            {tag: "colour well", path: "apps/settings/qml/ColorWell.qml", tail: true},
            {tag: "Viewer's Info", path: "apps/preview/qml/Viewer.qml", tail: true},
            {tag: "About This Wallpaper", path: "shell/desktop/AttributionCard.qml", tail: false},
            {tag: "tiling suggestions", path: "shell/overlay/TilingSuggestions.qml", tail: false},
            {tag: "Emoji & Characters", path: "shell/overlay/EmojiPanel.qml", tail: false},
            {tag: "weather location", path: "shell/widgets/LocationEditor.qml", tail: false},
            {tag: "Now Playing", path: "shell/overlay/NowPlayingPopover.qml", tail: false},
            {tag: "In Progress", path: "shell/overlay/OngoingPopover.qml", tail: true}
        ];
    }

    function test_thePopoversAreThePopover(data) {
        const text = source(data.path);
        compare((text.match(/\bPopover \{/g) ?? []).length, 1, data.path + " draws the one popover");
        verify(!/\bMaterial \{/.test(text), data.path + " draws no Mist of its own");
        verify(text.indexOf("Tokens.radiusMenu") < 0, data.path + ": no menu corner on a popover");
        compare(/tailEdge: (card\.tailEdge|"top"|"bottom"|"left"|"right")/.test(text), data.tail, data.path + (data.tail ? ": its tail points at what opened it" : ": no tail, nothing to point at"));
    }

    function test_theTailIsTheBodysMist() {
        pop.tailEdge = "top";
        const path = pop.tail.data[0];
        verify(Qt.colorEqual(path.fillColor, pop.body.fillColor));
        compare(path.strokeWidth, 0);
    }
}
