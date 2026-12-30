import QtQuick
import QtTest
import "../../shell/services/LidLogic.js" as Logic

// What closing the lid does (shell/services/LidLogic.js, Q-170): the choice for the power source in use, else what logind does.
TestCase {
    name: "LidLogic"

    function test_theSourceInUseDecides() {
        compare(Logic.choice(true, true, "stay", "sleep"), "stay");
        compare(Logic.choice(true, false, "stay", "sleep"), "sleep", "on the adapter, the battery's choice says nothing");
        compare(Logic.choice(true, false, "auto", "stay"), "stay");
        compare(Logic.choice(true, true, "auto", "stay"), "auto", "unplugged, the adapter's choice says nothing");
    }

    // Anything else leaves it to logind, as before the setting.
    function test_anythingElseIsLogind() {
        for (const odd of ["", "auto", "Stay", "lock", null, undefined, true, 1])
            compare(Logic.choice(true, true, odd, odd), "auto", String(odd));
        compare(Logic.choice(false, false, "stay", "stay"), "auto", "no battery: no such setting");
        compare(Logic.choice(undefined, undefined, "sleep", "sleep"), "auto");
    }
}
