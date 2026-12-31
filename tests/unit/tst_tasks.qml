import QtQuick
import QtTest
import "../../shell/services/TasksLogic.js" as Logic

// The person's tasks (docs/specs/tasks.md): what is typed, the order of the list, and the file.
TestCase {
    name: "Tasks"

    // A Wednesday.
    readonly property string today: "2026-12-30"

    function test_whatIsTyped_data() {
        return [
            {tag: "plain", typed: "  Buy   bread ", text: "Buy bread", day: "", first: false},
            {tag: "tomorrow", typed: "Call Ewa tomorrow", text: "Call Ewa", day: "2026-12-31", first: false},
            {tag: "demain", typed: "Appeler Awa demain !", text: "Appeler Awa", day: "2026-12-31", first: true},
            {tag: "today", typed: "!! Pay the rent today", text: "Pay the rent", day: "2026-12-30", first: true},
            {tag: "aujourd'hui", typed: "Payer le loyer aujourd’hui", text: "Payer le loyer", day: "2026-12-30", first: false},
            {tag: "after tomorrow", typed: "Rendre le livre après-demain", text: "Rendre le livre", day: "2027-01-01", first: false},
            {tag: "weekday", typed: "Send the report for Friday", text: "Send the report", day: "2027-01-01", first: false},
            {tag: "its own weekday", typed: "Réunion mercredi", text: "Réunion", day: "2027-01-06", first: false},
            {tag: "pour lundi", typed: "Préparer la salle pour lundi", text: "Préparer la salle", day: "2027-01-04", first: false},
            {tag: "le jeudi", typed: "Sortir les poubelles, le jeudi", text: "Sortir les poubelles", day: "2026-12-31", first: false},
            {tag: "day first", typed: "Tomorrow: water the plants", text: "water the plants", day: "2026-12-31", first: false},
            {tag: "a day alone", typed: "Friday", text: "Friday", day: "", first: false},
            {tag: "inside a word", typed: "Read Freitomorrow", text: "Read Freitomorrow", day: "", first: false},
            {tag: "in the middle", typed: "Tell Ewa today is fine", text: "Tell Ewa today is fine", day: "", first: false},
            {tag: "its own mark", typed: "Say hello!", text: "Say hello", day: "", first: true}
        ];
    }
    function test_whatIsTyped(row) {
        compare(Logic.read(row.typed, today), {text: row.text, day: row.day, first: row.first});
    }

    function test_nothingToDo() {
        for (const typed of ["", "   ", "!", " ! ! ", "\u200b"])
            compare(Logic.read(typed, today), null, typed);
        compare(Logic.read("x".repeat(500), today).text.length, Logic.TEXT_MAX);
        compare(Logic.read("a\u202eb\nc", today).text, "a b c", "one line, without what turns the letters round");
    }

    function test_whatSearchAsks_data() {
        return [
            {tag: "task", typed: "task buy bread tomorrow", text: "buy bread", day: "2026-12-31"},
            {tag: "add a task", typed: "Add a task: call Ewa", text: "call Ewa", day: ""},
            {tag: "todo", typed: "to-do water the plants", text: "water the plants", day: ""},
            {tag: "tâche", typed: "Tâche acheter du pain demain", text: "acheter du pain", day: "2026-12-31"},
            {tag: "nouvelle tâche", typed: "nouvelle tâche : ranger", text: "ranger", day: ""},
            {tag: "à faire", typed: "à faire les courses", text: "les courses", day: ""},
            {tag: "task manager", typed: "taskmanager", text: null},
            {tag: "the word alone", typed: "task", text: null},
            {tag: "the word and a space", typed: "tâches ", text: null},
            {tag: "another word", typed: "multitask now", text: null}
        ];
    }
    function test_whatSearchAsks(row) {
        const asked = Logic.asked(row.typed, today);
        if (row.text === null)
            compare(asked, null);
        else
            compare([asked.text, asked.day], [row.text, row.day]);
    }

    function test_theOrder() {
        const t = (id, more) => Object.assign({id: id, text: "t" + id, day: "", first: false, made: id, done: 0}, more);
        const items = [t(1, {}), t(2, {day: "2027-01-05"}), t(3, {first: true}), t(4, {day: today}), t(5, {day: "2026-12-28"}), t(6, {day: today, first: true}), t(7, {done: 50}), t(8, {done: 90}), t(9, {day: "2027-01-02"})];
        compare(Logic.ordered(items, today).map(x => x.id), [6, 5, 4, 3, 1, 9, 2, 8, 7]);
        compare(Logic.pressing(items, today).map(x => x.id), [6, 5, 4, 3]);
        compare(items.map(x => x.id), [1, 2, 3, 4, 5, 6, 7, 8, 9], "the list itself does not move");
        compare([Logic.isLate(items[4], today), Logic.isLate(items[3], today), Logic.isLate(t(1, {day: "2026-01-01", done: 3}), today)], [true, false, false]);
    }

    function test_theChanges() {
        const now = new Date(2026, 11, 30, 10).getTime();
        let items = Logic.added([], Logic.read("One !", today), now);
        items = Logic.added(items, Logic.read("Two tomorrow", today), now + 1);
        compare(items, [{id: 1, text: "One", day: "", first: true, made: now, done: 0}, {id: 2, text: "Two", day: "2026-12-31", first: false, made: now + 1, done: 0}]);
        const done = Logic.changed(items, 1, {done: now + 5});
        compare(items[0].done, 0);
        compare(Logic.swept(done, today), done, "what is done stays to the end of the day");
        compare(Logic.swept(done, "2026-12-31").map(t => t.id), [2]);
        compare(Logic.removed(items, 2).map(t => t.id), [1]);
        let many = [];
        for (let i = 0; i < Logic.MAX_ITEMS + 5; i++)
            many = Logic.added(many, {text: "t", day: "", first: false}, i);
        compare(many.length, Logic.MAX_ITEMS);
    }

    function test_theFile() {
        const items = [{id: 1, text: "Écrire à Awa", day: "2026-12-31", first: true, made: 5, done: 0}, {id: 3, text: "Fait", day: "", first: false, made: 6, done: 9}];
        compare(Logic.parse(Logic.serialize(items)), {ok: true, items: items});
        compare(Logic.parse(""), {ok: true, items: []});
        for (const text of ["null", "[]", "{", '{"v":2,"items":[]}', '{"v":1,"items":{}}', " ".repeat(5) + "x".repeat(Logic.MAX_FILE_CHARS)])
            compare(Logic.parse(text), {ok: false, items: []}, text.slice(0, 20));
        const odd = [null, 3, {id: 1}, {id: 1, text: "", day: "", made: 0, done: 0}, {id: 2, text: "a\nb", day: "", first: 1, made: 0, done: 0}, {id: 2, text: "twice", day: "", made: 0, done: 0},
            {id: 4, text: "x", day: "2026-02-30", made: 0, done: 0}, {id: -5, text: "x", day: "", made: 0, done: 0}, {id: 6, text: "x", day: "", made: 0, done: "no"}];
        compare(Logic.parse(JSON.stringify({v: 1, items: odd})), {ok: true, items: [{id: 2, text: "a b", day: "", first: false, made: 0, done: 0}]});
    }

    function test_theDays() {
        compare([Logic.isDay("2028-02-29"), Logic.isDay("2026-02-29"), Logic.isDay("2026-1-1"), Logic.isDay("1999-01-01"), Logic.isDay("")], [true, false, false, false, false]);
        compare(Logic.plusDays("2026-12-30", 3), "2027-01-02");
        compare(Logic.between("2026-12-30", "2027-01-02"), 3);
        // Over a change of hour.
        compare(Logic.between("2026-03-28", "2026-03-30"), 2);
        compare(Logic.plusDays("2026-10-24", 2), "2026-10-26");
    }
}
