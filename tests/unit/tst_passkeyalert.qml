pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import Grassfield.Ui
import "../../apps/passkeys/qml"

// The question of grassfield-passkeys (apps/passkeys/qml/PasskeyAlert.qml; ADR-0117, docs/specs/passkeys.md) offscreen: what each kind says, the site
// whole and as plain text, the account that is chosen, and that only its own button says yes.
TestCase {
    id: test
    name: "PasskeyAlert"
    when: windowShown

    QtObject {
        id: listener
        property var answers: []
        function answer(place: int): void {
            listener.answers = listener.answers.concat([place]);
        }
    }

    Component {
        id: alertComponent
        PasskeyAlert {
            asker: listener
        }
    }

    function openAlert(question: var): var {
        listener.answers = [];
        const alert = createTemporaryObject(alertComponent, test, {question: question});
        verify(alert !== null, "PasskeyAlert");
        alert.requestActivate();
        tryVerify(() => alert.active && alert.armed, 4000, "active and armed");
        return alert;
    }

    function find(item: var, matches: var): var {
        if (matches(item))
            return item;
        for (let i = 0; i < item.children.length; i++) {
            const found = test.find(item.children[i], matches);
            if (found)
                return found;
        }
        return null;
    }

    function text(alert: var, words: string): var {
        return test.find(alert.contentItem, i => i instanceof Text && i.visible && i.text.includes(words));
    }

    function press(alert: var, words: string): void {
        const button = test.find(alert.contentItem, i => i instanceof Button && i.visible && i.text === words);
        verify(button !== null, words);
        mouseClick(button, button.width / 2, button.height / 2);
        tryVerify(() => listener.answers.length === 1);
    }

    function test_each_kind_says_what_it_is_for_data(): var {
        return [
            {tag: "create", title: "Create a Passkey for This Site?", yes: "Create"},
            {tag: "replace", title: "Replace Your Passkey for This Site?", yes: "Replace"},
            {tag: "signin", title: "Sign In with Your Passkey?", yes: "Sign In"},
            {tag: "exists", title: "You Already Have a Passkey for This Site", yes: "OK"}
        ];
    }

    function test_each_kind_says_what_it_is_for(data: var): void {
        const alert = test.openAlert({kind: data.tag, site: "login.example.org", accounts: ["ewa@example.org (Ewa)"]});
        compare(alert.title, data.title);
        const site = test.text(alert, "login.example.org");
        compare(site.text, "login.example.org", "the site, alone on its line");
        compare(site.textFormat, Text.PlainText);
        verify(test.text(alert, "Account: ewa@example.org (Ewa).") !== null);
        verify(test.find(alert.contentItem, i => i instanceof Icon && i.visible && i.name === "key") !== null, "Grassfield's own key");
        verify(test.find(alert.contentItem, i => i instanceof Button && i.visible && i.primary && i.text !== "OK") === null, "no default button for a yes");
        test.press(alert, data.yes);
        compare(listener.answers, [0]);
    }

    function test_the_choice_of_a_key(): void {
        const alert = test.openAlert({kind: "choose", site: "", accounts: []});
        compare(alert.title, "Use a Passkey of This Computer?");
        verify(test.text(alert, "Nothing is signed yet.") !== null);
        test.press(alert, "Use This Computer");
        compare(listener.answers, [0]);
    }

    function test_no_is_no(): void {
        let alert = test.openAlert({kind: "signin", site: "example.org", accounts: ["ewa"]});
        test.press(alert, "Cancel");
        compare(listener.answers, [-1]);
        alert = test.openAlert({kind: "signin", site: "example.org", accounts: ["ewa"]});
        keyClick(Qt.Key_Return);
        wait(50);
        compare(listener.answers, [], "Return on the alert says nothing");
        keyClick(Qt.Key_Escape);
        compare(listener.answers, [-1]);
        alert = test.openAlert({kind: "exists", site: "example.org", accounts: ["ewa"]});
        verify(test.find(alert.contentItem, i => i instanceof Button && i.visible && i.text === "Cancel") === null, "nothing to refuse");
        alert.close();
        compare(listener.answers, [-1], "closed: the site is told nothing");
    }

    function test_the_account_is_chosen_among_several(): void {
        const alert = test.openAlert({kind: "signin", site: "example.org", accounts: ["one", "", "three"]});
        verify(test.text(alert, "Choose the account.") !== null);
        compare(alert.request.choices[0].options.map(o => o.label), ["one", "An account without a name", "three"]);
        alert.choiceValues = {account: "2"};
        test.press(alert, "Sign In");
        compare(listener.answers, [2]);
    }

    // What a site calls an account is text: no markup, no place holder.
    function test_a_name_is_only_text(): void {
        const name = "<b>%1</b> $& https://example.com";
        const alert = test.openAlert({kind: "signin", site: "xn--exmple-4nf.org", accounts: [name]});
        const line = test.text(alert, "Account: " + name + ".");
        verify(line !== null);
        compare(line.textFormat, Text.PlainText);
        verify(test.text(alert, "xn--exmple-4nf.org") !== null, "a domain in another alphabet is not made to look like another");
    }

    function test_the_longest_site_is_whole(): void {
        const site = [63, 63, 63, 61].map(n => "a".repeat(n)).join(".");
        const alert = test.openAlert({kind: "create", site: site, accounts: ["ewa"]});
        const line = test.text(alert, site);
        verify(line !== null);
        verify(!line.truncated && line.contentWidth <= line.width);
        verify(alert.height <= 768, "on a small screen too: " + alert.height);
    }
}
