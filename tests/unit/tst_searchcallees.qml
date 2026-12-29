import QtQuick
import QtTest
import "../../shell/search/Callees.js" as Callees

// Who can be called from Search (shell/search/Callees.js; cahier R-6.16.10, ADR-0111, docs/specs/connect.md).
TestCase {
    name: "SearchCallees"

    readonly property string pixel: "AA:BB:CC:DD:EE:0F"
    readonly property string iphone: "AA:BB:CC:DD:EE:10"
    readonly property var one: [{phone: pixel, name: "Pixel 9"}]
    readonly property var words: ({call: "Call %1"})

    function test_asked_data() {
        return [
            {tag: "ewa", words: "ewa", call: false},
            {tag: "call ewa", words: "ewa", call: true},
            {tag: " Appeler  Ewa Mensah ", words: "Ewa Mensah", call: true},
            {tag: "appelle ewa", words: "ewa", call: true},
            {tag: "téléphoner à ewa", words: "ewa", call: true},
            {tag: "telephone a ewa", words: "ewa", call: true},
            {tag: "téléphone à ewa", words: "ewa", call: true},
            {tag: "téléphoner ewa", words: "ewa", call: true},
            {tag: "dial 112", words: "112", call: true},
            // A noun is no order.
            {tag: "appel 2026", words: "appel 2026", call: false},
            {tag: "phone 2026", words: "phone 2026", call: false},
            {tag: "téléphone 2026", words: "téléphone 2026", call: false},
            {tag: "call", words: "call", call: false},
            {tag: "calla", words: "calla", call: false}
        ];
    }
    function test_asked(d) {
        compare(Callees.asked(d.tag), {words: d.words, call: d.call});
        compare(Callees.asked(""), {words: "", call: false});
    }

    function test_number_data() {
        return [
            {tag: "+237 699 12 34 56", want: "+237699123456"},
            {tag: "06\u202F12\u00A034-56.78", want: "0612345678"},
            {tag: "(415) 555-0132", want: "4155550132"},
            {tag: "112", want: ""},
            {tag: "call 112", want: "112"},
            {tag: "call 15", want: "15"},
            {tag: "call 21", want: ""},
            {tag: "+44 (0)20 7946 0958", want: "+442079460958"},
            {tag: "030/9018200", want: "0309018200"},
            {tag: "699 123 456 / 677 000 111", want: ""},
            {tag: "2026", want: ""},
            {tag: "29/12/2026", want: ""},
            {tag: "2026-12-29", want: ""},
            {tag: "call *21*699123456#", want: ""},
            {tag: "699123456#", want: ""},
            {tag: "699123456 ewa", want: ""},
            {tag: "call ewa", want: ""}
        ];
    }
    function test_number(d) {
        compare(Callees.number(Callees.asked(d.tag)), d.want);
    }

    function test_rows() {
        const ewa = {name: "Ewa", number: "+237699123456", phone: pixel};
        const rows = (query, people, callers) => Callees.rows(Callees.asked(query), people, callers, words);
        const found = rows("ewa", [ewa], one);
        compare(found.length, 1);
        compare(found[0].title, "Call Ewa");
        compare(found[0].subtitle, "+237699123456 \u00b7 Pixel 9");
        compare(found[0].ordered, false, "Return calls nobody who was not asked for");
        verify(rows("appeler ewa", [ewa], one)[0].ordered);
        compare(rows("ewa", [ewa], [{phone: iphone, name: "iPhone"}]), [], "their phone went");
        // A number: once, with each phone, and with the name of whoever has it.
        compare(rows("+237 699 12 34 56", [ewa], one).map(r => r.title), ["Call Ewa"]);
        compare(rows("699 12 34 57", [], one.concat([{phone: iphone, name: "iPhone"}])).map(r => r.title + " " + r.subtitle + " " + r.phone), ["Call 699123457 Pixel 9 " + pixel, "Call 699123457 iPhone " + iphone]);
        compare(rows("nobody", [], one), []);
        // The number that was asked for comes before whoever only has these digits in theirs, and its row stays the same one.
        const other = {name: "Ama", number: "+33611299900", phone: pixel};
        compare(rows("call 112", [other], one).map(r => r.title), ["Call 112", "Call Ama"]);
        compare(rows("611 299 900", [other], one).map(r => r.title), ["Call Ama"]);
        compare(rows("6112 9990", [other], one).map(r => r.title), ["Call Ama", "Call 61129990"]);
        compare(rows("call 0699123456", [ewa], one).map(r => r.title + r.key), ["Call Ewa" + rows("call 0699123456", [], one)[0].key]);
        compare(rows("call 699123456", [ewa], one.concat([{phone: iphone, name: "iPhone"}])).map(r => r.title + " " + r.phone), ["Call Ewa " + pixel, "Call 699123456 " + iphone]);
        compare(new Set(rows("call 699123456", [ewa, Object.assign({}, ewa, {name: "Ewa's home"})], one).map(r => r.key)).size, 2);
        compare(new Set(rows("call 112", [], one.concat([{phone: iphone, name: "iPhone"}])).map(r => r.key)).size, 2);
    }

    // The people of the words before stay while they go with the new ones: the list does not blink at each key.
    function test_still() {
        const ewa = {name: "\u00c9wa Ndongo-Biya", number: "+237699123456", phone: pixel};
        for (const words of ["e", "ewa", "bi ew", "NDONGO", "699 12", "+237699"])
            verify(Callees.still(ewa, words), words);
        for (const words of ["wa", "ewa x", "", "699 13", "-"])
            verify(!Callees.still(ewa, words), words);
    }
}
