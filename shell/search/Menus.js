.pragma library
.import "Ranking.js" as Ranking
.import Grassfield.Ui as Ui

// The menus of the application Search opened over, in the results (ADR-0067 D-6, ADR-0094 D-14; docs/specs/command-palette.md, slices M2 and M3):
// the commands of the tree that MenuBridge holds, and those that go with what is typed. Pure functions, unit-tested
// (tests/unit/tst_searchmenus.qml); Menus.qml runs them. A label can name a document: nothing here keeps, writes or logs one.

// The rows shown: fewer than the applications, since these are there whatever is looked for.
const MOST = 5;
// A command goes with the words when they begin a word of its label (Ranking.textScore). Inside a word, "on" would bring every "Icon" and "Zoom".
const LEAST = 65;
// From this score up, an application has the words in its name (a lower one, in its description).
const NAMED = 50;
// From this one up, a name begins with them.
const BEGINS = 80;
// Its place says the rest of the words ("edit find").
const PLACE = 50;
// The titles asked in one opening of Search: more than a menu bar has.
const TITLES = 20;

// Every command that can be chosen now: {id, label, path: ["Edit", "Find"], shortcut, on, choice, words: {label, place}}. `on`: true or false for a command that is one
// or the other, true or null for one of several choices (`choice`), null for the others. Left out: what the application hides or has disabled, separators, what only opens
// a menu, and a second command that reads the same in the same menu.
function commands(items) {
    const out = [];
    const seen = new Set();
    const walk = (list, path) => {
        for (const it of list || []) {
            if (!it.visible || !it.enabled || it.type === "separator" || it.label === "")
                continue;
            if (it.submenu) {
                walk(it.children, path.concat([it.label]));
                continue;
            }
            const c = {id: it.id, label: it.label, path: path, shortcut: it.shortcut, choice: it.toggleType === "radio", on: it.toggleType === "" ? null : it.toggleState === 1 ? true : it.toggleType === "radio" ? null : false};
            // A title of the bar that opens nothing is no command of a menu.
            if (path.length === 0 || seen.has(key(c)))
                continue;
            seen.add(key(c));
            c.words = {label: Ui.SearchIndex.folding(it.label), place: Ui.SearchIndex.folding(path.join(" "))};
            out.push(c);
        }
    };
    walk(items, []);
    return out;
}

// What tells a command from another: its place and its label, not the number the application gave it, which can change with each reading of its menus.
function key(command) {
    return command.path.concat([command.label]).join("\n");
}

// The titles of the bar that came with nothing under them: an application that fills a menu when it opens says so there (Electron). A submenu inside a menu is
// not one of them: asking for each took up to 0.7 s and made an application write a file (docs/specs/command-palette.md, "M1 report"). Those of `asked` were
// asked already in this opening: with them there are never more than TITLES, whatever an application answers.
function unfilled(items, asked) {
    return (items || []).filter(it => it.visible && it.enabled && it.submenu && it.children.length === 0 && asked.indexOf(it.id) < 0).map(it => it.id).slice(0, Math.max(0, TITLES - asked.length));
}

// What a command is worth for the words typed (folded), 0 when it does not go with them.
function score(command, q) {
    const label = command.words.label;
    const s = Ranking.textScore(label, q);
    if (s >= LEAST)
        return s;
    const words = q.split(" ");
    return words.length > 1 && words.every(w => Ranking.wordStart(label, w) || Ranking.wordStart(command.words.place, w)) && words.some(w => Ranking.wordStart(label, w)) ? PLACE : 0;
}

// The commands that go with the query, each with its score, the best first, then in the menus' order.
function match(list, query) {
    const q = Ui.SearchIndex.folding(query);
    if (q.length < 2)
        return [];
    return list.map((c, i) => ({command: c, score: score(c, q), at: i})).filter(h => h.score > 0).sort((a, b) => b.score - a.score || a.at - b.at).slice(0, MOST).map(h => Object.assign({score: h.score}, h.command));
}

// Whether a command of the menus is the best result, for its score, that of the best application and that of the best command or Settings page of the computer.
// Return must do the same thing whatever window is in front: an application found by its name keeps its place, and so does a command that begins with the words.
function first(score, app, other) {
    return score > other && app < NAMED && other < BEGINS;
}

// The command a row was made from, in the menus as they are now: null when it went, was disabled, or its place or its label changed.
function still(items, wanted) {
    return commands(items).find(c => key(c) === wanted) || null;
}
