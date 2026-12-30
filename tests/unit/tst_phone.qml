import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/phone/qml" as Phone

// Grassfield Phone's window (apps/phone/qml, docs/specs/phone.md) with a fake backend: the keys and the keyboard, a name, what Return does, a code,
// several phones, and why nobody can be called. The backend's own logic has its gtest cases (tests/unit/phone).
TestCase {
    id: testCase
    name: "Phone"
    width: 400
    height: 300
    visible: true
    when: windowShown

    property var backend: null
    property var win: null

    Component {
        id: fakeBackend
        QtObject {
            property string state: "ready"
            property string phoneName: "Pixel <b>9</b>"
            property var phones: [{id: "A", name: "Pixel 9"}]
            property string phone: "A"
            property bool names: true
            property string words: ""
            property var people: []
            property bool looking: false
            property bool placing: false
            property var asked: []
            property string appearanceMode: "light"
            property string accent: "green"
            property bool canMinimize: true
            property string titlebarDoubleClick: "fill"
            signal placed(bool done)
            signal failed(string message)
            function callable(typed: string): string {
                return /^\+?[0-9 ]{3,}$/.test(typed) ? typed : "";
            }
            function isDigits(typed: string): bool {
                return /^[0-9+*# ]*$/.test(typed);
            }
            function sameNumber(a: string, b: string): bool {
                return a.replace(/ /g, "").endsWith(b.replace(/ /g, ""));
            }
            function place(number: string): void {
                asked.push(phone + " " + number);
            }
            function openSettings(section: string): void {
                asked.push(section);
            }
        }
    }
    Component {
        id: mainWindow
        Phone.Main {
            globalMenu: false
        }
    }
    readonly property var ama: ({name: "Ama", number: "+237 699 12 34 56", phone: "A", phoneName: "Pixel 9"})
    readonly property var amadou: ({name: "Amadou", number: "688 00 00 00", phone: "B", phoneName: "iPhone"})

    function init(): void {
        testCase.backend = createTemporaryObject(fakeBackend, testCase);
        testCase.win = createTemporaryObject(mainWindow, testCase, {backend: testCase.backend});
        verify(testCase.win !== null);
        testCase.win.requestActivate();
        tryCompare(testCase.win, "active", true);
        waitForRendering(testCase.win.contentItem);
        tryCompare(testCase.find("number"), "activeFocus", true);
    }

    // The window goes before the backend it reads.
    function cleanup(): void {
        testCase.win.destroy();
        tryVerify(() => !testCase.win);
    }

    function find(name: string): var {
        const item = findChild(testCase.win.contentItem, name);
        verify(item !== null, name);
        return item;
    }
    function type(text: string): void {
        for (const c of text)
            keyClick(c);
    }

    function test_the_keys_dial(): void {
        const field = testCase.find("number"), call = testCase.find("call");
        verify(!call.enabled);
        verify(!testCase.find("keydelete").enabled);
        for (const key of "+1123")
            mouseClick(testCase.find("key" + key));
        compare(field.text, "+1123");
        verify(field.activeFocus, "the field keeps the keyboard");
        mouseClick(testCase.find("keydelete"));
        // A key writes where the cursor is, and over what is selected.
        field.cursorPosition = 0;
        mouseClick(testCase.find("keydelete"));
        compare(field.text, "+112");
        field.select(0, 2);
        mouseClick(testCase.find("key0"));
        compare(field.text, "012");
        compare(testCase.backend.words, "012");
        mouseClick(call);
        compare(testCase.backend.asked, ["A 012"]);
        testCase.backend.placing = true;
        verify(!call.enabled);
        keyClick(Qt.Key_Return);
        compare(testCase.backend.asked.length, 1, "one at a time");
        testCase.backend.placing = false;
        testCase.backend.placed(true);
        verify(testCase.find("notice").visible);
        verify(!testCase.win.wrong);
        testCase.backend.placed(false);
        verify(testCase.win.wrong);
        keyClick(Qt.Key_5);
        verify(!testCase.find("notice").visible, "said until something else is typed");
    }

    function test_return_calls_a_number(): void {
        testCase.type("112");
        keyClick(Qt.Key_Return);
        compare(testCase.backend.asked, ["A 112"]);
    }

    function test_whose_number(): void {
        compare(testCase.find("whose").text, "Name or number");
        testCase.type("699123456");
        compare(testCase.find("whose").text, " ");
        testCase.backend.people = [testCase.ama];
        compare(testCase.find("whose").text, "Ama");
        compare(testCase.win.callee, "699123456", "the number typed is the one called");
    }

    function test_a_name_is_chosen_then_called(): void {
        testCase.type("am");
        verify(!testCase.find("keys").visible);
        compare(testCase.backend.words, "am");
        testCase.backend.phones = [{id: "A", name: "Pixel 9"}, {id: "B", name: "iPhone"}];
        testCase.backend.people = [testCase.ama, testCase.amadou];
        verify(!testCase.find("call").enabled);
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Return);
        compare(testCase.backend.asked, [], "Return chooses");
        compare(testCase.find("number").text, "Amadou");
        compare(testCase.find("whose").text, "688 00 00 00");
        verify(testCase.find("keys").visible);
        compare(testCase.backend.phone, "B", "the phone that has the number");
        keyClick(Qt.Key_Return);
        compare(testCase.backend.asked, ["B 688 00 00 00"]);
        // A key begins another number.
        mouseClick(testCase.find("key1"));
        compare(testCase.find("number").text, "1");
        verify(testCase.win.to === null);
    }

    function test_a_person_clicked(): void {
        testCase.type("ama");
        testCase.backend.people = [testCase.ama];
        const list = testCase.find("people");
        tryVerify(() => list.itemAtIndex(0) !== null);
        mouseClick(list.itemAtIndex(0));
        compare(testCase.win.callee, testCase.ama.number);
        compare(testCase.backend.asked, []);
    }

    function test_nobody_found(): void {
        testCase.type("zoe");
        verify(testCase.find("nobody").visible);
        keyClick(Qt.Key_Return);
        compare(testCase.backend.asked, []);
        testCase.backend.looking = true;
        verify(!testCase.find("nobody").visible);
        testCase.backend.looking = false;
        testCase.backend.names = false;
        verify(testCase.find("nobody").detail !== "");
    }

    function test_a_code_is_not_called(): void {
        testCase.type("*#06#");
        verify(testCase.find("keys").visible);
        verify(!testCase.find("call").enabled);
        verify(testCase.find("notice").visible);
        keyClick(Qt.Key_Return);
        compare(testCase.backend.asked, []);
    }

    function test_which_phone(): void {
        verify(!testCase.find("phones").visible);
        testCase.backend.phones = [{id: "A", name: "Pixel 9"}, {id: "B", name: "iPhone"}];
        verify(testCase.find("phones").visible);
        testCase.find("phones").picked("B");
        testCase.type("112");
        keyClick(Qt.Key_Return);
        compare(testCase.backend.asked, ["B 112"]);
    }

    function test_why_nobody_can_be_called_data(): var {
        return [
            {tag: "off", section: "connect"},
            {tag: "none", section: "bluetooth"},
            {tag: "refused", section: "connect"},
            {tag: "closed", section: "connect"},
            {tag: "away", section: ""},
            {tag: "opening", section: ""}
        ];
    }
    function test_why_nobody_can_be_called(data: var): void {
        const says = testCase.find("phoneState");
        verify(!says.visible);
        testCase.backend.state = data.tag;
        verify(says.visible);
        verify(says.text !== "");
        compare(says.busy, data.tag === "opening");
        compare(says.actionText !== "", data.section !== "");
        if (data.section !== "") {
            says.actionTriggered();
            compare(testCase.backend.asked, [data.section]);
        }
        testCase.win.call();
        compare(testCase.backend.asked.filter(a => a.startsWith("A")), []);
    }

    // Nothing leaves the window it is in, at its smallest and larger.
    function test_the_column_fits(): void {
        testCase.backend.phones = [{id: "A", name: "Pixel 9"}, {id: "B", name: "iPhone"}];
        testCase.win.say("The call could not be placed.", true);
        const notice = testCase.find("notice");
        tryVerify(() => notice.mapToItem(null, 0, notice.height).y <= testCase.win.height - Tokens.spacingSm);
        testCase.win.width = 700;
        const call = testCase.find("call");
        tryVerify(() => Math.abs(call.mapToItem(null, call.width / 2, 0).x - 350) <= 1);
    }
}
