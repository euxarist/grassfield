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

    // Taken before the adapter is unplugged, when it changes nothing meanwhile.
    function test_theBatterysStayIsHeldAhead() {
        verify(Logic.holds(true, true, "stay", "sleep", ""), "the source in use");
        verify(Logic.holds(true, false, "sleep", "stay", ""));
        verify(!Logic.holds(true, true, "sleep", "stay", "ignore"));
        verify(Logic.holds(true, false, "stay", "auto", "ignore"));
        verify(Logic.holds(true, false, "stay", "auto", "lock"));
        for (const rule of ["suspend", "hibernate", "", undefined])
            verify(!Logic.holds(true, false, "stay", "auto", rule), "logind would sleep on the adapter, or nobody knows: " + rule);
        verify(!Logic.holds(true, false, "stay", "sleep", "ignore"), "Sleep on the adapter");
        verify(!Logic.holds(false, false, "stay", "stay", "ignore"), "no battery: no such setting");
    }

    function test_logindsRuleOnTheAdapter() {
        compare(Logic.ruleOnPower('s "ignore"\ns "suspend"\n'), "ignore");
        compare(Logic.ruleOnPower('s ""\ns "suspend-then-hibernate"\n'), "suspend-then-hibernate", "without its own rule, the one of the battery");
        for (const odd of ["", "s \"ignore\"", "Call failed: no such thing\n", undefined])
            compare(Logic.ruleOnPower(odd), "", String(odd));
    }

    // When to ask again whose session is on the screen: as gdbus writes it.
    function test_theSeatSaysWhoIsThere() {
        verify(Logic.seatMoved("The name org.freedesktop.login1 is owned by :1.5"));
        verify(Logic.seatMoved("/org/freedesktop/login1/seat/seat0: org.freedesktop.DBus.Properties.PropertiesChanged ('org.freedesktop.login1.Seat', {'ActiveSession': <('4', objectpath '/org/freedesktop/login1/session/_34')>}, @as [])"));
        for (const other of ["Monitoring signals on object /org/freedesktop/login1/seat/seat0 owned by org.freedesktop.login1", "", null, undefined,
            "/org/freedesktop/login1/seat/seat0: org.freedesktop.DBus.Properties.PropertiesChanged ('org.freedesktop.login1.Seat', {'IdleHint': <true>}, @as [])"])
            verify(!Logic.seatMoved(other), String(other));
    }

    // Anything else leaves it to logind, as before the setting.
    function test_anythingElseIsLogind() {
        for (const odd of ["", "auto", "Stay", "lock", null, undefined, true, 1])
            compare(Logic.choice(true, true, odd, odd), "auto", String(odd));
        compare(Logic.choice(false, false, "stay", "stay"), "auto", "no battery: no such setting");
        compare(Logic.choice(undefined, undefined, "sleep", "sleep"), "auto");
    }
}
