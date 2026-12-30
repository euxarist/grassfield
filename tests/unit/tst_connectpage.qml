import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/settings/qml/Connect.js" as Connect
import "../../apps/settings/qml/ConnectApp.js" as ConnectApp
import "../../apps/settings/qml" as SettingsQml

// Settings > Connect (ADR-0103; docs/specs/connect.md): what the two sources answer (Connect.js), what the pane shows and sends, and
// the pairing sheet's stages, over a fake backend.
TestCase {
    id: testCase
    name: "ConnectPage"
    width: 760
    height: 1100
    visible: true
    when: windowShown

    readonly property string phone: "a1b2c3d4_e5f6_4789_8abc_def012345678"
    readonly property string desk: "d1b2c3d4_e5f6_4789_8abc_def012345678"

    Component {
        id: fakeBackend
        QtObject {
            property bool devSession: false
            property bool connectSignals: true
            property var pendingActions: ({})
            property var queries: []
            property var acts: []
            property var ops: []
            property var followed: []
            signal finished(string tag, bool ok, string output)
            signal failed(string tag, string reason)
            signal failureDetail(string tag, string detail)
            signal busChanged(string what)
            function followBus(what: string): void {
                followed.push(what);
            }
            function query(argv: var, tag: string): void {
                queries.push(argv);
            }
            function busQuery(what: string, tag: string): void {
                queries.push(what);
            }
            function act(what: string, argv: var, tag: string): bool {
                acts.push(argv);
                return true;
            }
            function busAct(what: string, op: var, tag: string): bool {
                ops.push(op);
                return true;
            }
            function askShellForPhoneCamera(use: string, tag: string): void {
                acts.push([use, tag]);
            }
        }
    }

    Component {
        id: serviceComp
        SettingsQml.SystemService {}
    }
    Component {
        id: pageComp
        SettingsQml.ConnectPage {
            width: 700
            height: 1000
        }
    }
    Component {
        id: pairComp
        SettingsQml.ConnectPairSheet {}
    }
    Component {
        id: deviceComp
        SettingsQml.ConnectDeviceSheet {}
    }
    Component {
        id: clipboardComp
        SettingsQml.ConnectClipboardSheet {}
    }
    Component {
        id: phoneComp
        SettingsQml.ConnectPhoneSheet {}
    }
    Component {
        id: appComp
        SettingsQml.ConnectAppSheet {}
    }
    Component {
        id: spyComp
        SignalSpy {}
    }

    function device(id: string, name: string, extra: var): var {
        return Object.assign({id: id, name: name, kind: "phone", pairing: "none", reachable: true, code: "", failure: "", battery: -1, charging: false, lastSeen: 0,
            canRing: true, usable: ["notifications", "files"], allowed: {notifications: true, files: true}}, extra ?? {});
    }

    function stateOf(devices: var): string {
        return JSON.stringify({version: 1, running: true, engine: true, name: "desk", addresses: [], devices: devices});
    }

    function make(way: string, devices: var): var {
        const backend = createTemporaryObject(fakeBackend, testCase);
        const system = createTemporaryObject(serviceComp, testCase, {backend: backend});
        const page = createTemporaryObject(pageComp, testCase, {backend: backend, system: system});
        verify(page);
        backend.finished("connect.set", way !== "", way);
        if (devices !== null)
            backend.finished("connect.state", true, stateOf(devices));
        return {backend: backend, system: system, page: page};
    }

    function lastOp(t: var): var {
        return t.backend.ops[t.backend.ops.length - 1];
    }

    function texts(item: Item, out: var): var {
        if (!item.visible)
            return out;
        const label = item as Text;
        if (label && label.text !== "")
            out.push(label.text);
        for (const c of item.children)
            texts(c, out);
        return out;
    }

    function says(page: Item, words: string): bool {
        return texts(page, []).some(t => t.indexOf(words) >= 0);
    }

    function button(item: Item, label: string): Button {
        const self = item as Button;
        if (self?.text === label)
            return self;
        for (const c of item.children) {
            const found = button(c, label);
            if (found)
                return found;
        }
        return null;
    }

    // ---- Connect.js ----

    function test_waysOfTheCommand() {
        compare(Connect.parseWay("on open\n"), {on: true, way: "open"});
        compare(Connect.parseWay("off missing"), {on: false, way: "missing"});
        for (const bad of ["", "on", "on ajar", "maybe open", "on open now", undefined])
            compare(Connect.parseWay(bad), null);
        compare(Connect.turn(true), ["/usr/lib/grassfield/grassfield-connect-set", "on"]);
        compare(Connect.turn(false), ["/usr/lib/grassfield/grassfield-connect-set", "off"]);
    }

    function test_stateIsCheckedFieldByField() {
        compare(Connect.parseState("nonsense"), null);
        compare(Connect.parseState("{\"version\":2,\"devices\":[]}"), null);
        compare(Connect.parseState("{\"running\":false}").running, false);
        const s = Connect.parseState(stateOf([
            device(phone, "", {battery: 140, kind: "toaster", code: "D8A6", failure: "bored", usable: ["files", "sorcery"], allowed: {files: "yes"}}),
            device("../../etc", "bad id"), {id: desk, pairing: "married"}, null]));
        compare(s.devices.length, 1);
        const d = s.devices[0];
        compare([d.name, d.battery, d.kind, d.code, d.failure, d.usable, d.allowed.files], [phone, -1, "other", "", "", ["files"], false]);
    }

    function test_rowsAreSortedAndSplit() {
        const s = Connect.parseState(stateOf([
            device(phone, "zed", {pairing: "paired", reachable: false}), device(desk, "bee", {pairing: "paired"}),
            device("e1b2c3d4_e5f6_4789_8abc_def012345678", "ann"), device("f1b2c3d4_e5f6_4789_8abc_def012345678", "zoe", {pairing: "asking"}),
            device("91b2c3d4_e5f6_4789_8abc_def012345678", "gone", {reachable: false})]));
        compare(Connect.paired(s.devices).map(d => d.name), ["bee", "zed"]);
        compare(Connect.nearby(s.devices).map(d => d.name), ["zoe", "ann"]);
    }

    function test_actionsRefuseWhatIsNotOne() {
        compare(Connect.pair("x"), null);
        compare(Connect.allow(phone, "clipboard", true), {op: "connect.allow", id: phone, permission: "clipboard", on: true});
        compare(Connect.allow(phone, "pointer", true), null);
        compare(Connect.allow(phone, "files", 1), {op: "connect.allow", id: phone, permission: "files", on: false});
        compare(Connect.address(" 10.0.0.7 ", true), {op: "connect.address", address: "10.0.0.7", on: true});
        for (const bad of ["", "a b", "a\nb", "x".repeat(254)])
            compare(Connect.address(bad, true), null);
    }

    // ---- the pane ----

    function test_offItSaysWhatTurningItOnDoes_data() {
        return [{tag: "missing", way: "off missing", words: "installs KDE Connect"}, {tag: "closed", way: "off closed", words: "opens the firewall"},
            {tag: "none", way: "off none", words: "can see this computer and its name"}, {tag: "open", way: "off open", words: "are kept while it is off"},
            {tag: "other", way: "off other", words: "can see this computer and its name"}, {tag: "no command", way: "", words: "is not available"}];
    }
    function test_offItSaysWhatTurningItOnDoes(data) {
        const t = make(data.way, null);
        verify(says(t.page, data.words), data.words);
        verify(!says(t.page, "Nearby Devices"));
        verify(!says(t.page, "My Devices"));
        compare(t.backend.followed, ["connect"]);
    }

    function test_theSwitchRunsTheCommandAndWaitsForIt() {
        const t = make("off closed", null);
        t.page.turn(true);
        compare(t.backend.acts, [["/usr/lib/grassfield/grassfield-connect-set", "on"]]);
        t.backend.pendingActions = {"connect.turn.act": "connect on"};
        verify(t.page.turning);
        verify(says(t.page, "Setting up Connect"));
        t.backend.pendingActions = {};
        t.backend.queries = [];
        t.backend.finished("connect.turn.act", true, "");
        compare(t.backend.queries, [Connect.QUERY, "connect.state"]);
    }

    function test_aFailureToTurnOnIsSaid() {
        const t = make("off closed", null);
        t.backend.failed("connect.turn.act", "another installation is running");
        verify(says(t.page, "another installation is running"));
    }

    function test_onItListsTheDevicesAndAsksThemToShowThemselves() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "paired", battery: 64}), device(desk, "bureau")]);
        verify(says(t.page, "Pixel"));
        verify(says(t.page, "Battery 64%"));
        verify(says(t.page, "bureau"));
        verify(says(t.page, "“desk”"));
        compare(t.backend.ops, [{op: "connect.refresh"}]);
        verify(!says(t.page, "firewall"));
    }

    function test_aClosedFirewallCanBeOpenedAgain() {
        const t = make("on closed", []);
        verify(says(t.page, "The firewall is closed"));
        t.backend.finished("connect.set", true, "on other");
        verify(says(t.page, "not managed here"));
        verify(!says(t.page, "The firewall is closed"));
    }

    function test_aChangeDuringAReadingIsReadAfterIt() {
        const t = make("on open", []);
        t.backend.queries = [];
        t.backend.busChanged("connect");
        t.backend.busChanged("connect");
        t.backend.busChanged("nm");
        compare(t.backend.queries, ["connect.state"]);
        t.backend.finished("connect.state", true, stateOf([]));
        compare(t.backend.queries, ["connect.state", "connect.state"]);
        t.backend.finished("connect.state", false, "");
        compare(t.page.reading.running, true, "one late answer empties nothing");
    }

    function test_aDeviceThatAsksIsShownOnce() {
        const t = make("on open", []);
        const spy = createTemporaryObject(spyComp, testCase, {target: t.page, signalName: "pairRequested"});
        const asks = stateOf([device(phone, "Pixel", {pairing: "asking", code: "D8A69204"})]);
        t.backend.finished("connect.state", true, asks);
        t.backend.finished("connect.state", true, asks);
        compare(spy.count, 1);
        compare(spy.signalArguments[0][0], phone);
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel")]));
        t.backend.finished("connect.state", true, asks);
        compare(spy.count, 2, "a new question is a new one");
    }

    // The phones connected over Bluetooth, whose calls come here (R-6.16.1).
    function test_theCallsOfAPhone() {
        const t = make("on open", []);
        const spy = createTemporaryObject(spyComp, testCase, {target: t.page, signalName: "bluetoothRequested"});
        verify(says(t.page, "No phone in Bluetooth gives its calls"));
        const read = phones => t.backend.finished("connect.state", true, JSON.stringify(Object.assign(JSON.parse(stateOf([])), {phones: phones})));
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: true}, {address: "aa", name: "x", calls: true}, null]);
        compare(t.page.phones, [{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: true, link: "open", names: true}]); // the last two came later than "calls"
        verify(says(t.page, "Calls of “Pixel”"));
        verify(!says(t.page, "No phone in Bluetooth") && !says(t.page, "Not connected. Bring it near"));
        const toggle = findChild(t.page, "calls-AA:BB:CC:DD:EE:0F");
        verify(toggle.checked);
        toggle.toggled(false);
        compare(lastOp(t), {op: "connect.calls", address: "AA:BB:CC:DD:EE:0F", on: false});
        // The answer moves the switch in place: the keyboard stays on it.
        toggle.forceActiveFocus();
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: false}]);
        verify(!toggle.checked && toggle.activeFocus);
        // Away, it stays in the list and says why nothing rings here; switched off, there is nothing to say.
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: true, link: "away"}]);
        verify(says(t.page, "Not connected. Bring it near this computer, with its Bluetooth on."));
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: true, link: "closed"}]);
        verify(!says(t.page, "Not connected. Bring it near") && says(t.page, "Connected, but its calls do not come here. Turn this off and on again to ask for them."));
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: true, link: "opening"}]);
        verify(!says(t.page, "Not connected. Bring it near") && !says(t.page, "Connected, but"));
        // It does not give its contacts: where to allow them, and only while its calls come.
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: true, link: "open", names: false}]);
        verify(says(t.page, "Its calls show numbers. For names, allow contacts for this computer in the phone’s Bluetooth settings."));
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: true, link: "open", names: true}]);
        verify(!says(t.page, "Its calls show numbers"));
        read([{address: "AA:BB:CC:DD:EE:0F", name: "Pixel", calls: false, link: "away"}]);
        verify(!says(t.page, "Not connected. Bring it near"));
        compare(Connect.calls("AA:BB", true), null);
        compare(spy.count, 0);
        t.backend.finished("connect.state", true, JSON.stringify({running: false}));
        verify(!says(t.page, "in Bluetooth"));
    }

    // ---- the notifications of a phone without an app (lot C5) ----

    readonly property string other: "AA:BB:CC:DD:EE:0F"

    function readAlerts(t: var, alerts: var): void {
        t.backend.finished("connect.state", true, JSON.stringify(Object.assign(JSON.parse(stateOf([])), {alerts: alerts})));
    }

    function test_alertsAreCheckedFieldByField() {
        compare(Connect.parseAlerts(null), {available: false, name: "", inviting: false, phones: []});
        const parsed = Connect.parseAlerts({available: 1, name: "atelier", inviting: true, phones: [{address: other, name: "Ewa’s phone", on: true, state: "live"}, {address: other, state: "here"},
                {address: "x", state: "live"}, null]});
        compare(parsed, {available: false, name: "atelier", inviting: true, phones: [{address: other, name: "Ewa’s phone", on: true, state: "live", messages: false, messagesState: "away"}]});
        compare(Connect.parseAlertPhone({address: other, state: "live", messages: "yes", messagesState: "refused"}), {address: other, name: "", on: false, state: "live", messages: false, messagesState: "refused"});
        compare(Connect.alerts("x", true), null);
        compare(Connect.texts("x", true), null);
    }

    function test_theNotificationsOfAPhoneWithoutAnApp() {
        const t = make("on open", []);
        const spy = createTemporaryObject(spyComp, testCase, {target: t.page, signalName: "phoneRequested"});
        verify(says(t.page, "No iPhone added"));
        verify(says(t.page, "it cannot show itself to an iPhone"));
        readAlerts(t, {available: true, name: "atelier", inviting: false, phones: [{address: other, name: "Ewa’s phone", on: true, state: "waiting"}]});
        verify(says(t.page, "Notifications of “Ewa’s phone”"));
        verify(says(t.page, "nothing received yet"));
        verify(!says(t.page, "it cannot show itself to an iPhone"));
        const toggle = findChild(t.page, "alerts-" + other);
        verify(toggle.checked);
        toggle.forceActiveFocus();
        toggle.toggled(false);
        compare(lastOp(t), {op: "connect.alerts", address: other, on: false});
        readAlerts(t, {available: true, name: "atelier", inviting: false, phones: [{address: other, name: "Ewa’s phone", on: false, state: "away"}]});
        verify(!toggle.checked && toggle.activeFocus);
        verify(!says(t.page, "Not Connected"));
        t.page.phoneRequested();
        compare(spy.count, 1);
    }

    // Its messages (lot C7): a switch of their own, and what to do on the iPhone when it does not give them.
    function test_theMessagesOfAPhoneWithoutAnApp() {
        const t = make("on open", []);
        const read = (messages, state) => readAlerts(t, {available: true, name: "atelier", inviting: false, phones: [{address: other, name: "Ewa’s phone", on: true, state: "live", messages: messages, messagesState: state}]});
        read(false, "away");
        verify(says(t.page, "Messages of “Ewa’s phone”"));
        const toggle = findChild(t.page, "texts-" + other);
        verify(!toggle.checked);
        toggle.forceActiveFocus();
        toggle.toggled(true);
        compare(lastOp(t), {op: "connect.texts", address: other, on: true});
        read(true, "waiting");
        verify(toggle.checked && toggle.activeFocus);
        verify(says(t.page, "Asking the iPhone"));
        read(true, "refused");
        verify(says(t.page, "next to “atelier” and allow messages and contacts"));
        read(true, "ready");
        verify(says(t.page, "Read and answered in Messages"));
        verify(!says(t.page, "allow messages and contacts"));
    }

    function test_thisComputerShowsItselfWhileTheSheetIsOpen() {
        const t = make("on open", []);
        const idle = {available: true, name: "atelier", inviting: false, phones: []};
        readAlerts(t, idle);
        const sheet = createTemporaryObject(phoneComp, testCase, {page: t.page});
        sheet.open();
        compare(lastOp(t), {op: "connect.invite", on: true});
        verify(says(sheet, "choose “atelier”"));
        verify(says(sheet, "Waiting for an iPhone"));
        compare(sheet.extraButtons.map(b => b.id), ["app"]);
        compare(findChild(sheet, "steps").steps.map(s => s.picture), ["bluetooth", "share", "messages"]);
        readAlerts(t, Object.assign({}, idle, {inviting: true}));
        readAlerts(t, Object.assign({}, idle, {inviting: true, phones: [{address: other, name: "Ewa’s phone", on: true, state: "live"}]}));
        verify(!says(sheet, "Waiting for an iPhone"));
        verify(says(sheet, "Notifications of “Ewa’s phone”"));
        findChild(sheet, "texts-" + other).toggled(true);
        compare(lastOp(t), {op: "connect.texts", address: other, on: true});
        // The service stopped by itself.
        readAlerts(t, idle);
        verify(says(sheet, "no longer shows itself"));
        sheet.extra("again");
        compare(lastOp(t), {op: "connect.invite", on: true});
        verify(!says(sheet, "no longer shows itself"));
        // Files and the clipboard need the app: the other guide.
        const app = createTemporaryObject(spyComp, testCase, {target: sheet, signalName: "appRequested"});
        sheet.extra("app");
        compare(app.count, 1);
        tryVerify(() => !sheet.shown);
        compare(lastOp(t), {op: "connect.invite", on: false});
    }

    // ---- the guide that adds a phone (CN-24) ----

    function test_theGuideShowsTheCodeOfTheStoreThatIsChosen() {
        const t = make("on open", []);
        const asked = createTemporaryObject(spyComp, testCase, {target: t.page, signalName: "appRequested"});
        verify(says(t.page, "No paired devices"));
        findChild(t.page, "addPhone").clicked();
        compare(asked.count, 1);
        const sheet = createTemporaryObject(appComp, testCase, {page: t.page});
        t.backend.ops = [];
        sheet.openFor("play");
        verify(sheet.shown);
        compare(lastOp(t), {op: "connect.refresh"}, "it looks for the phone at once");
        const steps = findChild(sheet, "steps");
        const address = () => ConnectApp.STORES.find(s => JSON.stringify(ConnectApp.code(s.id)) === JSON.stringify(steps.steps[0].code)).address;
        compare(address(), "https://play.google.com/store/apps/details?id=org.kde.kdeconnect_tp");
        verify(says(sheet, "look for KDE Connect in Google Play"));
        verify(says(sheet, "choose “desk”"));
        verify(says(sheet, "allow KDE Connect what you want to have here"));
        compare(sheet.extraButtons, []);
        findChild(sheet, "stores").picked("fdroid");
        compare(address(), "https://f-droid.org/packages/org.kde.kdeconnect_tp/");
        compare(steps.steps[0].codeName, "QR code of KDE Connect in F-Droid");
        verify(says(sheet, "look for KDE Connect in F-Droid"));
        // An iPhone's app does less, and the rest has its own sheet.
        findChild(sheet, "stores").picked("appstore");
        compare(address(), "https://apps.apple.com/app/id1580245991");
        verify(says(sheet, "look for KDE Connect in the App Store"));
        verify(says(sheet, "carries files and the clipboard"));
        verify(says(sheet, "Keep it open while something is on its way"));
        const iphone = createTemporaryObject(spyComp, testCase, {target: sheet, signalName: "iphoneRequested"});
        compare(sheet.extraButtons.map(b => b.id), ["iphone"]);
        sheet.extra("iphone");
        compare(iphone.count, 1);
        verify(!sheet.shown);
    }

    function test_theGuideShowsThePhoneAsSoonAsItIsFound() {
        const old = "c1b2c3d4_e5f6_4789_8abc_def012345678";
        const mine = device(old, "Tablet", {kind: "tablet", pairing: "paired"});
        const t = make("on open", [mine, device(desk, "Desk", {kind: "desktop"})]);
        const sheet = createTemporaryObject(appComp, testCase, {page: t.page});
        const read = devices => {
            t.page.refresh();
            t.backend.finished("connect.state", true, stateOf(devices));
        };
        sheet.openFor("play");
        verify(says(sheet, "Waiting for a phone or a tablet"));
        verify(!says(sheet, "Desk"), "a computer nearby is not a phone");
        verify(!says(sheet, "Tablet"), "nor one that was paired before");
        read([mine, device(desk, "Desk", {kind: "desktop"}), device(phone, "Pixel")]);
        verify(!says(sheet, "Waiting for a phone or a tablet"));
        const pair = createTemporaryObject(spyComp, testCase, {target: t.page, signalName: "pairRequested"});
        findChild(sheet, "found-" + phone).pairRequested();
        compare(pair.signalArguments[0][0], phone);
        read([mine, device(phone, "Pixel", {pairing: "asking", code: "D8A69204"})]);
        verify(says(sheet, "Wants to pair with this computer"));
        // Paired: it stays, for the last step.
        read([mine, device(phone, "Pixel", {pairing: "paired"})]);
        verify(sheet.shown);
        verify(says(sheet, "Pixel"));
        verify(says(sheet, "Paired with this computer"));
        verify(!says(sheet, "Waiting for a phone or a tablet"));
        // Its own sheet is one click away: the text messages are allowed there.
        const choose = createTemporaryObject(spyComp, testCase, {target: t.page, signalName: "deviceRequested"});
        const may = findChild(sheet, "may-" + phone);
        verify(may.visible);
        may.clicked();
        compare(choose.signalArguments[0][0], phone);
        // Opened again: that phone is one of the devices now.
        sheet.close();
        sheet.openFor("play");
        verify(says(sheet, "Waiting for a phone or a tablet"));
        verify(!says(sheet, "Pixel"));
    }

    // No phone came in the time that one on the same network needs: the guide says what may keep it away.
    function test_theGuideSaysWhatMayKeepAPhoneAway() {
        const t = make("on open", []);
        const sheet = createTemporaryObject(appComp, testCase, {page: t.page});
        const patience = findChild(sheet, "patience");
        verify(!patience.running);
        sheet.openFor("play");
        compare([patience.running, patience.interval], [true, Tokens.settingsConnectAdviceMs]);
        verify(!says(sheet, "Nothing yet"));
        patience.triggered();
        verify(says(sheet, "Nothing yet. The device has to be on the same network as this computer"));
        verify(says(sheet, "Add Address…"));
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel")]));
        verify(!patience.running && !says(sheet, "Nothing yet"));
        sheet.close();
        t.backend.finished("connect.state", true, stateOf([]));
        sheet.openFor("play");
        verify(!says(sheet, "Nothing yet"), "it looks again");
    }

    function test_theGuideTakesTheKeyboardBack() {
        const t = make("on open", [device(phone, "Pixel")]);
        const sheet = createTemporaryObject(appComp, testCase, {page: t.page});
        sheet.resume();
        verify(!sheet.shown, "only a guide that is open");
        sheet.openFor("fdroid");
        const above = createTemporaryObject(pairComp, testCase, {page: t.page});
        above.openFor(phone);
        above.close();
        sheet.resume();
        compare([sheet.shown, sheet.store], [true, "fdroid"]);
        keyClick(Qt.Key_Return);
        verify(!sheet.shown, "Done answers Return again");
    }

    // Off, or behind a closed firewall, no phone would ever show in it; the pane says why above.
    function test_noGuideWhenNoPhoneCouldBeFound() {
        for (const [way, devices, can] of [["off open", null, false], ["on closed", [], false], ["on open", [], true], ["on none", [], true], ["on other", [], true]]) {
            const t = make(way, devices);
            const add = findChild(t.page, "addPhone");
            compare(add.visible && add.enabled, can, way);
            const iphone = createTemporaryObject(phoneComp, testCase, {page: t.page});
            compare(iphone.extraButtons.length, can ? 1 : 0, way);
        }
    }

    // ---- the pairing sheet ----

    function test_pairingFromHere() {
        const t = make("on open", [device(phone, "Pixel", {failure: "refused"})]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        t.backend.ops = [];
        sheet.openFor(phone);
        verify(sheet.shown);
        compare(lastOp(t), {op: "connect.pair", id: phone});
        compare(sheet.stage, "asked", "the refusal of an earlier question is not this one's");
        // An answer that was on its way when the service took the question says nothing about it.
        t.page.refresh();
        t.backend.finished("connect.pair.act", true, "");
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {failure: "refused"})]));
        compare(sheet.stage, "asked");
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {pairing: "asked", code: "D8A69204"})]));
        compare([sheet.stage, sheet.code, sheet.showCancel], ["asked", "D8A69204", false]);
        verify(says(sheet, "D8A69204"));
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {failure: "timeout"})]));
        compare(sheet.stage, "timeout");
        verify(says(sheet, "did not answer in time"));
        verify(!says(sheet, "D8A69204"));
        sheet.extra("again");
        compare(lastOp(t), {op: "connect.pair", id: phone});
        compare(sheet.stage, "asked");
        t.backend.finished("connect.pair.act", true, "");
        // Accepted there: the codes are compared here too, and Return does not pair.
        const accepted = () => t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {pairing: "confirming", code: "D8A69204"})]));
        accepted();
        verify(sheet.shown);
        compare([sheet.stage, sheet.code, sheet.showCancel, sheet.confirmText], ["confirming", "D8A69204", true, "Pair"]);
        verify(says(sheet, "Pair only if both devices show this code."));
        tryCompare(sheet, "holdInput", false);
        sheet.handleKey(Qt.Key_Return, false);
        compare(lastOp(t), {op: "connect.answer", id: phone, on: false});
        sheet.openFor(phone);
        accepted();
        sheet.confirm();
        compare(lastOp(t), {op: "connect.answer", id: phone, on: true, code: "D8A69204"});
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {pairing: "paired"})]));
        verify(!sheet.shown, "paired: nothing is left to say");
    }

    // A first pairing: the device never failed, so nothing but the question holds the sheet open. It stays, with the code, whatever else ends.
    function test_theFirstPairingKeepsItsSheet() {
        const t = make("on open", [device(phone, "Pixel")]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        const read = more => t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", more)]));
        sheet.openFor(phone);
        // The guide's search ends, and is read, while the question is on its way.
        t.backend.finished("connect.act", true, "");
        read({});
        compare([sheet.shown, sheet.stage], [true, "asked"]);
        t.backend.finished("connect.pair.act", true, "");
        // One reading that does not come ends nothing.
        t.backend.finished("connect.state", false, "");
        compare([sheet.shown, sheet.stage], [true, "asked"]);
        t.page.refresh();
        read({pairing: "asked", code: "D8A69204"});
        compare([sheet.shown, sheet.stage, sheet.code], [true, "asked", "D8A69204"]);
        verify(says(sheet, "D8A69204"));
        read({pairing: "asked", code: "D8A69204"});
        verify(sheet.shown);
        // The answer has its sheet too.
        read({failure: "refused"});
        compare([sheet.shown, sheet.stage], [true, "refused"]);
        verify(says(sheet, "“Pixel” did not accept"));
    }

    // The device refused before anyone could read that it was asked.
    function test_anAnswerThatComesAtOnceIsSaid() {
        const t = make("on open", [device(phone, "Pixel")]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        sheet.openFor(phone);
        t.backend.finished("connect.pair.act", true, "");
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {failure: "refused"})]));
        compare([sheet.shown, sheet.stage], [true, "refused"]);
        // Try Again after a question that did not leave: the failure goes, the question takes its place at once.
        sheet.extra("again");
        t.backend.failed("connect.pair.act", "the device is no longer there");
        t.backend.finished("connect.pair.act", false, "");
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel")]));
        compare([sheet.shown, sheet.stage], [true, "failed"]);
        sheet.extra("again");
        compare([sheet.shown, sheet.stage], [true, "asked"]);
    }

    // A device that takes its own question back ends it, whatever failed before.
    function test_anOldFailureIsNotThisQuestions() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "asking", code: "D8A69204"})]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        t.backend.failed("connect.pair.act", "the device is no longer there");
        t.backend.failed("connect.act", "the device is no longer there");
        sheet.openFor(phone);
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel")]));
        verify(!sheet.shown);
    }

    // The sheet was closed before the other device accepted: the row says that an answer is waited for, and the clipboard is asked about after it.
    function test_aDeviceThatAcceptedWaitsForTheAnswerHere() {
        const devices = [device(phone, "Pixel", {pairing: "confirming", code: "D8A69204"})];
        compare(Connect.asking(devices, []), phone, "offered by itself, like a device that asks");
        compare(Connect.asking(devices, [phone]), "");
        compare(Connect.pending(devices), [phone]);
        const t = make("on open", devices);
        verify(says(t.page, "Waiting for you to compare the codes"));
        verify(says(t.page, "Answer…"));
    }

    function test_cancelCallsOffAQuestionAskedFromHere() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "asked", code: "D8A69204"})]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        t.backend.ops = [];
        sheet.openFor(phone);
        compare(t.backend.ops, [], "the question under way is not asked twice");
        sheet.confirm();
        compare(lastOp(t), {op: "connect.answer", id: phone, on: false});
        verify(!sheet.shown);
    }

    // The other device chooses when it accepts: a click or a key that was on its way to Cancel does not become Pair.
    function test_anAnswerThatArrivesUnderTheClickPairsNothing_data() {
        return [{tag: "accepted there", from: "asked", to: "confirming"}, {tag: "the sheet that opens by itself", from: "", to: "asking"}];
    }
    function test_anAnswerThatArrivesUnderTheClickPairsNothing(data) {
        const name = "A telephone with quite a long name, 36";
        const t = make("on open", [device(phone, name, {pairing: data.from || data.to, code: "D8A69204"})]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        t.backend.ops = [];
        sheet.openFor(phone);
        if (data.from !== "")
            t.backend.finished("connect.state", true, stateOf([device(phone, name, {pairing: data.to, code: "D8A69204"})]));
        compare([sheet.stage, sheet.confirmText, sheet.holdInput], [data.to, "Pair", true]);
        sheet.handleKey(Qt.Key_Return, false);
        verify(sheet.shown, "nothing answers yet");
        compare(t.backend.ops, []);
        tryCompare(sheet, "holdInput", false);
        sheet.confirm();
        compare(lastOp(t), {op: "connect.answer", id: phone, on: true, code: "D8A69204"});
    }

    // The device takes its question back and asks again between two readings: a new code, compared anew.
    // The device accepts while Cancel is held down: its button says Pair by then.
    function test_cancelNeverPairs() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "asked", code: "D8A69204"})]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        sheet.openFor(phone);
        tryCompare(sheet, "holdInput", false);
        waitForRendering(sheet);
        const cancel = button(sheet, "Cancel");
        mousePress(cancel);
        verify(cancel.down);
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {pairing: "confirming", code: "D8A69204"})]));
        mouseRelease(cancel);
        verify(!t.backend.ops.some(o => o.op === "connect.answer"), JSON.stringify(t.backend.ops));
        verify(sheet.shown);
        tryCompare(sheet, "confirmEnabled", true);
        mouseClick(button(sheet, "Pair"));
        compare(lastOp(t), {op: "connect.answer", id: phone, on: true, code: "D8A69204"});
    }

    function test_anotherCodeIsAnotherQuestion() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "asking", code: "D8A69204"})]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        t.backend.ops = [];
        sheet.openFor(phone);
        tryCompare(sheet, "holdInput", false);
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {pairing: "asking", code: "11112222"})]));
        compare([sheet.code, sheet.confirmEnabled], ["11112222", false], "a click meant for the first one says nothing");
        sheet.confirm();
        verify(sheet.shown);
        compare(t.backend.ops, []);
        tryCompare(sheet, "confirmEnabled", true);
        sheet.confirm();
        compare(lastOp(t), {op: "connect.answer", id: phone, on: true, code: "11112222"});
        // A device whose code never stops changing holds nothing but Pair.
        for (const [code, no] of [["33334444", () => sheet.handleKey(Qt.Key_Escape, false)], ["55556666", () => button(sheet, "Don’t Pair").clicked()]]) {
            sheet.openFor(phone);
            tryCompare(sheet, "holdInput", false);
            t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {pairing: "asking", code: code})]));
            verify(!sheet.confirmEnabled);
            no();
            compare([sheet.shown, lastOp(t)], [false, {op: "connect.answer", id: phone, on: false}], code);
        }
        // Nothing to compare: nothing to say yes to.
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel", {pairing: "asking", code: ""})]));
        sheet.openFor(phone);
        verify(!sheet.confirmEnabled);
    }

    function test_answeringADeviceThatAsks() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "asking", code: "D8A69204"})]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        sheet.openFor(phone);
        verify(sheet.showCancel);
        tryCompare(sheet, "holdInput", false);
        sheet.handleKey(Qt.Key_Return, false);
        compare(lastOp(t), {op: "connect.answer", id: phone, on: false}, "Return never pairs");
        sheet.openFor(phone);
        sheet.confirm();
        compare(lastOp(t), {op: "connect.answer", id: phone, on: true, code: "D8A69204"});
        // The device takes its question back while the sheet is up.
        sheet.openFor(phone);
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel")]));
        verify(!sheet.shown);
    }

    function test_aQuestionThatCannotBeAskedIsSaid() {
        const t = make("on open", [device(phone, "Pixel")]);
        const sheet = createTemporaryObject(pairComp, testCase, {page: t.page});
        sheet.openFor(phone);
        t.backend.failed("connect.pair.act", "the device is no longer there");
        t.backend.finished("connect.pair.act", false, "");
        compare(sheet.stage, "failed");
        t.backend.finished("connect.state", true, stateOf([]));
        compare(sheet.stage, "gone");
        verify(says(sheet, "“Pixel” is no longer in reach"));
    }

    // ---- a device's sheet ----

    function test_aDevicesPermissions() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "paired", battery: 64, charging: true, allowed: {notifications: true, files: false}})]);
        const sheet = createTemporaryObject(deviceComp, testCase, {page: t.page});
        sheet.openFor(phone);
        verify(says(sheet, "64%, charging"));
        verify(says(sheet, "Send files and links here"));
        verify(!says(sheet, "Change this computer’s volume"), "only what the device can use");
        t.page.allow(phone, "files", true);
        compare(lastOp(t), {op: "connect.allow", id: phone, permission: "files", on: true});
        t.backend.finished("connect.state", true, stateOf([device(phone, "Pixel")]));
        verify(!sheet.shown, "unpaired from the other side");
    }

    // What fails is said in the sheet where it was asked, not in the pane behind it.
    function test_whatFailsIsSaidInTheDevicesSheet() {
        const t = make("on open", [device(phone, "Pixel", {pairing: "paired"})]);
        const sheet = createTemporaryObject(deviceComp, testCase, {page: t.page});
        const fails = () => {
            t.backend.failed("connect.act", "KDE Connect did not complete it");
            t.backend.finished("connect.act", false, "");
        };
        // Something else failed before it opened.
        fails();
        verify(says(t.page, "The change could not be made"));
        sheet.openFor(phone);
        compare(sheet.errorText, "");
        const ring = button(sheet, "Make It Ring");
        ring.clicked();
        compare(lastOp(t), {op: "connect.ring", id: phone});
        fails();
        verify(says(sheet, "“Pixel” did not answer."));
        verify(!says(t.page, "The change could not be made"));
        ring.clicked();
        compare(sheet.errorText, "", "asked again");
        findChild(sheet, "may-files").toggled(false);
        fails();
        verify(says(sheet, "The change could not be made: KDE Connect did not complete it."));
        t.page.system.errors = {"connect.act": t.page.system.busyMark};
        verify(says(sheet, "Another change is still in progress. Try again when it is done."), sheet.errorText);
        sheet.asked = "ring";
        t.page.system.errors = {};
        t.page.system.errors = {"connect.act": t.page.system.busyMark};
        compare(sheet.errorText, "Another change is still in progress. Try again when it is done.", "a ring that was not asked is not a device that did not answer");
        t.page.system.errors = {"connect.act": "KDE Connect did not complete it"};
        sheet.close();
        verify(!says(t.page, "The change could not be made"), "it was read");
        fails();
        verify(says(t.page, "The change could not be made"));
    }

    // R-6.16.6: what a device has not is said, once it is known what it has.
    function test_aDeviceSaysWhatItHasNot() {
        const paired = more => [device(phone, "Pixel", Object.assign({pairing: "paired"}, more))];
        const t = make("on open", paired({usable: ["notifications", "calls", "files", "clipboard", "media", "volume"], allowed: {}}));
        const sheet = createTemporaryObject(deviceComp, testCase, {page: t.page});
        sheet.openFor(phone);
        verify(says(sheet, "Its app does not offer: this computer’s notifications, its pointer and keyboard, its text messages, its files."));
        verify(says(sheet, "sent from its KDE Connect app"), "a phone's own copies need a tap there");
        verify(says(sheet, "What a password manager marks as secret stays here; any other password you copy goes too."));
        t.backend.finished("connect.state", true, stateOf(paired({kind: "laptop", usable: ["files", "clipboard", "media", "volume", "mirror", "control"]})));
        verify(says(sheet, "Its app does not offer: its notifications."));
        verify(!says(sheet, "sent from its KDE Connect app"));
        verify(says(sheet, "What a password manager marks as secret stays here; any other password you copy goes too."));
        t.backend.finished("connect.state", true, stateOf(paired({usable: []})));
        verify(says(sheet, "shown once it is connected"));
        verify(!says(sheet, "does not offer"));
    }

    // Between two Grassfield computers (CN-15): a switch of its own, off, that says what it lets the other one read; never missing elsewhere.
    function test_aComputerMayAskWhatIsOpen() {
        const paired = more => [device(phone, "Study", Object.assign({pairing: "paired", kind: "desktop"}, more))];
        const t = make("on open", paired({usable: ["files", "clipboard", "session", "media", "volume", "mirror", "control"], allowed: {files: true}}));
        const sheet = createTemporaryObject(deviceComp, testCase, {page: t.page});
        sheet.openFor(phone);
        verify(says(sheet, "Ask what is open here"));
        verify(says(sheet, "the names of your desktops, apps and documents"));
        t.page.allow(phone, "session", true);
        compare(lastOp(t), {op: "connect.allow", id: phone, permission: "session", on: true});
        t.backend.finished("connect.state", true, stateOf(paired({usable: ["files", "clipboard", "media", "volume", "mirror", "control"]})));
        verify(!says(sheet, "Ask what is open here"));
        verify(says(sheet, "Its app does not offer: its notifications."), "not named where there is no Grassfield");
    }

    // Lot C6: a phone's messages and files (CN-18, CN-19) and one mouse for both (CN-20) are what this computer may do with it.
    function test_whatThisComputerMayDoWithIt() {
        const paired = more => [device(phone, "Study", Object.assign({pairing: "paired", kind: "desktop", usable: ["files", "control", "input"]}, more))];
        const t = make("on open", paired({allowed: {input: false}, edge: "sideways"}));
        const sheet = createTemporaryObject(deviceComp, testCase, {page: t.page});
        sheet.openFor(phone);
        compare(sheet.switches, [["files", "control"], ["input"]]);
        verify(says(sheet, "This device may") && says(sheet, "This computer may"));
        verify(says(sheet, "Move the pointer and type here") && says(sheet, "never while it asks for a password."));
        verify(says(sheet, "text goes to the clipboard. Only while this computer is unlocked."));
        verify(says(sheet, "Use this mouse and keyboard on it"));
        const edge = findChild(sheet, "edge");
        verify(!edge.visible, "nowhere to go while it is off");
        compare(edge.value, "");
        t.page.allow(phone, "input", true);
        compare(lastOp(t), {op: "connect.allow", id: phone, permission: "input", on: true});
        t.backend.finished("connect.state", true, stateOf(paired({allowed: {input: true}, edge: "right"})));
        verify(edge.visible);
        compare(edge.displayText, "To the Right");
        edge.picked("above");
        compare(lastOp(t), {op: "connect.edge", id: phone, edge: "above"});
        t.backend.finished("connect.state", true, stateOf(paired({kind: "phone", usable: ["messages", "browse"]})));
        compare(sheet.switches, [[], ["messages", "browse"]]);
        verify(!says(sheet, "This device may"));
        verify(says(sheet, "Read and send its text messages") && says(sheet, "Open its files"));
        verify(!edge.visible);
    }

    // CN-7: the clipboard is asked about once, right after a pairing, whoever asked for it.
    function test_theClipboardIsAskedAboutAfterAPairing() {
        const all = {usable: ["files", "clipboard"], allowed: {files: true}};
        const now = (id, more) => device(id, id === phone ? "Pixel" : "Desk", Object.assign({}, all, more));
        const t = make("on open", [now(phone, {}), now(desk, {pairing: "paired"})]);
        const spy = createTemporaryObject(spyComp, testCase, {target: t.page, signalName: "clipboardRequested"});
        const read = devices => t.backend.finished("connect.state", true, stateOf(devices));
        read([now(phone, {}), now(desk, {pairing: "paired"})]);
        compare(spy.count, 0, "a device paired before is not asked about");
        // From here, the other device accepting before the question was even read back.
        t.page.pair(phone);
        t.backend.finished("connect.pair.act", true, "");
        read([now(phone, {pairing: "paired"}), now(desk, {pairing: "paired"})]);
        compare(spy.count, 1);
        compare(spy.signalArguments[0][0], phone);
        compare(spy.signalArguments[0][1], "Pixel");
        compare(spy.signalArguments[0][2], true, "a phone");
        read([now(phone, {pairing: "paired"}), now(desk, {pairing: "paired"})]);
        compare(spy.count, 1, "once");
        // The device asked, and was answered here.
        read([now(phone, {pairing: "asking"})]);
        read([now(phone, {pairing: "paired"})]);
        compare(spy.count, 2);
        // A question refused, then one of a device that has no clipboard, or that is allowed already.
        read([now(phone, {pairing: "asking"})]);
        read([now(phone, {})]);
        read([now(phone, {pairing: "asking"})]);
        read([now(phone, {pairing: "paired", usable: ["files"]})]);
        read([now(phone, {pairing: "asking"})]);
        read([now(phone, {pairing: "paired", allowed: {files: true, clipboard: true}})]);
        compare(spy.count, 2);

        const sheet = createTemporaryObject(clipboardComp, testCase);
        const yes = createTemporaryObject(spyComp, testCase, {target: sheet, signalName: "share"});
        sheet.openFor(phone, "Pixel", true);
        verify(says(sheet, "Share the clipboard with “Pixel”?"));
        sheet.cancel();
        compare(yes.count, 0);
        // It opens by itself: a Return or a click meant for what was there before shares nothing.
        sheet.openFor(phone, "Pixel", true);
        sheet.handleKey(Qt.Key_Return, false);
        verify(sheet.holdInput && sheet.shown);
        compare(yes.count, 0);
        tryCompare(sheet, "holdInput", false);
        sheet.handleKey(Qt.Key_Return, false);
        compare(yes.signalArguments[0][0], phone);
    }

    // Any phone can be the camera (docs/specs/phone-camera.md): with Connect off too, the shell's panel says what it needs.
    function test_thePhoneAsACamera() {
        const t = make("off missing", null);
        for (const [name, use] of [["phoneCamera", "camera"], ["phoneScan", "documents"]]) {
            const way = findChild(t.page, name);
            verify(way !== null && way.visible && way.enabled, name);
            verify(way.Accessible.name.length > way.text.length, "a name that says what it opens");
            t.backend.acts = [];
            way.clicked();
            compare(t.backend.acts, [[use, "connect.camera.act"]]);
        }
        t.backend.failed("connect.camera.act", "shell");
        t.backend.finished("connect.camera.act", false, "");
        verify(t.system.errors["connect.camera.act"], "a shell that does not answer is said");
    }

    // The question and the switch that keeps its answer say the same of a phone, and the same of a computer.
    function test_theClipboardsQuestionSaysWhatItsSwitchSays_data() {
        return [{tag: "phone", mine: "What you copy there is sent from its KDE Connect app."}, {tag: "tablet", mine: "What you copy there is sent from its KDE Connect app."},
            {tag: "laptop", mine: "What you copy on one can be pasted on the other."}, {tag: "desktop", mine: "What you copy on one can be pasted on the other."}];
    }
    function test_theClipboardsQuestionSaysWhatItsSwitchSays(data) {
        const t = make("on open", [device(phone, "Pixel", {kind: data.tag, pairing: "paired", usable: ["clipboard"], allowed: {}})]);
        const own = createTemporaryObject(deviceComp, testCase, {page: t.page});
        own.openFor(phone);
        const question = createTemporaryObject(clipboardComp, testCase);
        question.openFor(phone, "Pixel", Connect.handheld(data.tag));
        const line = own.lineOf("clipboard");
        verify(line.indexOf(data.mine) >= 0, line);
        verify(line.indexOf("What a password manager marks as secret stays here; any other password you copy goes too.") > 0, line);
        compare(question.message, line + " You can change this at any time.");
    }
}
