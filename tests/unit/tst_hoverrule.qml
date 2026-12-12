import QtQuick
import QtTest
import Grassfield.Ui

// One hover rule for every control (owner decision Q-46; UI audit of 2026-12-12, D1 and K2; docs/design-system.md section 8,
// Hover, and 16.1, Interaction): the hover fill shows in the frame the pointer arrives and fades out in motion.fast when it goes.
TestCase {
    id: tc

    name: "HoverRule"
    width: 300
    height: 120
    visible: true
    when: windowShown

    Button {
        id: button
        x: 20
        y: 20
        text: "Hover"
    }

    ToolButton {
        id: tool
        x: 200
        y: 20
        iconName: "plus"
        accessibleName: "Add"
    }

    function hoverFill(item) {
        for (let i = 0; i < item.children.length; i++) {
            const c = item.children[i];
            if (c.objectName === "hoverFill")
                return c;
            const deeper = hoverFill(c);
            if (deeper)
                return deeper;
        }
        return null;
    }

    function test_theHoverShowsAtOnceAndFadesOut() {
        const fill = hoverFill(button);
        verify(fill !== null, "the button's hover fill");
        mouseMove(tc, 1, 1);
        tryCompare(fill, "opacity", 0, 1000);
        mouseMove(button, button.width / 2, button.height / 2);
        tryVerify(() => button.hovered, 1000);
        compare(fill.opacity, 1, "in the frame the pointer arrives");
        mouseMove(tc, 1, 1);
        tryVerify(() => !button.hovered, 1000);
        verify(fill.opacity > 0, "it fades out: not gone at once");
        tryCompare(fill, "opacity", 0, Tokens.motionFast + 1000, "gone after motion.fast");
    }

    function test_aToolButtonsHoverShowsAtOnce() {
        mouseMove(tc, 1, 1);
        mouseMove(tool, tool.width / 2, tool.height / 2);
        tryVerify(() => tool.hovered, 1000);
        const plate = tool.background;
        verify(plate !== null);
        verify(plate.color.a > 0, "the hover fill at once");
        mouseMove(tc, 1, 1);
        tryVerify(() => !tool.hovered, 1000);
        verify(plate.color.a > 0, "it fades out");
        tryVerify(() => plate.color.a === 0, Tokens.motionFast + 1000, "gone after motion.fast");
    }
}
