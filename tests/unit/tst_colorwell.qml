import QtQuick
import QtTest
import "../../apps/settings/qml"
import Grassfield.Ui

// Settings colour well: the typed #rrggbb field follows the colour however it changes (swatch, host, typing).
TestCase {
    id: testCase
    name: "ColorWell"
    width: 400
    height: 400
    visible: true
    when: windowShown

    Component {
        id: wellComponent
        ColorWell {
            accessibleName: "Test"
            color: "#e5484d"
            presets: [
                {color: "#00ff00", name: "Green"},
                {color: "#e5484d", name: "Red"}
            ]
        }
    }

    function test_fieldFollowsTheColour() {
        const well = createTemporaryObject(wellComponent, testCase);
        verify(well);
        compare(well.hexInput.text, "#e5484d");
        // Typed hex: applied as it is typed.
        let edited = [];
        well.edited.connect(c => edited.push(c));
        well.hexInput.text = "";
        well.hexInput.insert(0, "#00ff00");
        well.hexInput.textEdited();
        compare(edited[edited.length - 1], "#00ff00");
        compare(well.shown, "#00ff00");
        // The typed text stays as typed while it names the colour.
        compare(well.hexInput.text, "#00ff00");
        // Then a swatch is picked (the host keeps its stored colour #e5484d: the bound colour does not change).
        well.pick("#e5484d", true);
        compare(well.shown, "#e5484d");
        compare(well.hexInput.text, "#e5484d");
        // Another pick, and the field keeps following (the binding is not broken by the earlier assignment).
        well.pick("#336699", true);
        compare(well.hexInput.text, "#336699");
    }

    function test_fieldFollowsTheHost() {
        const well = createTemporaryObject(wellComponent, testCase);
        verify(well);
        well.hexInput.text = "";
        well.hexInput.insert(0, "#00ff00");
        well.hexInput.textEdited();
        compare(well.shown, "#00ff00");
        // The host stores another colour (Reset Colour, the file edited by hand, another window).
        well.color = "#ffffff";
        compare(well.shown, "#ffffff");
        compare(well.hexInput.text, "#ffffff");
        well.color = "#000000";
        compare(well.hexInput.text, "#000000");
    }

    function test_partialTypingIsLeftAlone() {
        const well = createTemporaryObject(wellComponent, testCase);
        verify(well);
        well.hexInput.text = "";
        well.hexInput.insert(0, "#00f");
        well.hexInput.textEdited();
        // Fewer than six digits while typing changes nothing and is not overwritten.
        compare(well.shown, "#e5484d");
        compare(well.hexInput.text, "#00f");
        well.hexInput.text = "#00";
        well.hexInput.textEdited();
        compare(well.shown, "#e5484d");
        compare(well.hexInput.text, "#00");
        // A complete colour typed in the long form is applied.
        well.hexInput.text = "#0000ff";
        well.hexInput.textEdited();
        compare(well.shown, "#0000ff");
    }

    function test_shortFormIsExpandedWhenEditingFinishes() {
        const well = createTemporaryObject(wellComponent, testCase);
        verify(well);
        let edited = [];
        well.edited.connect(c => edited.push(c));
        well.hexInput.text = "#0f0";
        well.hexInput.textEdited();
        compare(edited.length, 0);
        // Return: the short form becomes #rrggbb, which is all that is stored.
        well.hexInput.editingFinished();
        compare(edited[edited.length - 1], "#00ff00");
        compare(well.shown, "#00ff00");
        compare(well.hexInput.text, "#00ff00");
        // Without the hash, upper case.
        well.hexInput.text = "F80";
        well.hexInput.editingFinished();
        compare(edited[edited.length - 1], "#ff8800");
        compare(well.hexInput.text, "#ff8800");
        // Not a colour: reverts, nothing stored.
        const n = edited.length;
        well.hexInput.text = "#0g";
        well.hexInput.editingFinished();
        compare(edited.length, n);
        compare(well.hexInput.text, "#ff8800");
    }

    function named(item, name) {
        const stack = [item];
        while (stack.length > 0) {
            const it = stack.shift();
            if (it.objectName === name)
                return it;
            for (let i = 0; i < it.children.length; i++)
                stack.push(it.children[i]);
        }
        return null;
    }

    // The well opens the one popover (UI audit of 2026-12-12, K6): radius.popover, its tail on the edge facing the well and
    // pointing at its centre, a tail's height clear of it.
    function test_theWellOpensThePopover() {
        const well = createTemporaryObject(wellComponent, testCase, {x: 40, y: 40});
        verify(well);
        well.show();
        const pop = named(testCase.Window.contentItem, "colorWellPopover");
        verify(pop !== null && pop.visible);
        compare(pop.radius, Tokens.radiusPopover);
        compare(pop.tailEdge, "top", "below the well, the tail on its top edge");
        verify(pop.tail.visible);
        const tip = pop.tail.mapToItem(well, pop.tail.width / 2, 0);
        fuzzyCompare(tip.x, well.width / 2, 1, "the tip at the well's centre");
        verify(tip.y > well.height, "under the well");
        fuzzyCompare(tip.y, well.height + Tokens.spacingXs, 1, "a gap of spacing.xs between the well and the tip");
        well.hide();
    }
}
