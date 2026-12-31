import QtQuick
import Quickshell
import Quickshell.Io
import "search/LocalModel.js" as Ollama
import "search/Say.js" as Say

// Scores a model of the local Ollama, or one of the services (SAY_SERVICE, through grassfield-ask), on the sentences of tests/fixtures/say (ADR-0094 D-10), with the very request and the very checks of
// Search (shell/search/Say.js). Started by scripts/dev/say-score.sh; the sentences are the only text it sends, with the menus of the file when it has some
// (`menus`, docs/specs/say.md section 5): as in Search, they go only when the closed list has nothing for the sentence, or a place for the window in front.
ShellRoot {
    id: root

    readonly property string model: Quickshell.env("SAY_MODEL")
    readonly property string service: Quickshell.env("SAY_SERVICE") ?? ""
    readonly property string base: "http://127.0.0.1:11434"
    readonly property int volume: 50
    readonly property int louder: 10
    property var data: null
    // The request with the actions in Grassfield's apps (docs/specs/say.md section 6): asked for, or what José would send with this model.
    readonly property bool appsToo: Quickshell.env("SAY_APPS") === "1" || Quickshell.env("SAY_APPS") !== "0" && Say.appsOffered(service !== "" ? service : model)
    // Whether `s` goes with it, as José decides (Say.forApps).
    function withApps(s: var): bool {
        return appsToo && Say.forApps(Say.sentence(s.say));
    }
    property int index: 0
    // {en: [right, all], fr: [right, all]}, the answers of another form (what Search refuses), and the time of each answer.
    property var score: ({en: [0, 0], fr: [0, 0]})
    property int refusedForm: 0
    property int wrongRuns: 0
    property var times: []
    // The answers to the first request, for the sentences over menus, and the menus that were read last.
    property var firsts: []
    property string over: ""

    FileView {
        path: Quickshell.env("SAY_SENTENCES")
        onLoaded: {
            root.data = JSON.parse(text());
            root.next();
        }
    }

    function next(): void {
        if (index >= data.sentences.length) {
            nextMenus();
            return;
        }
        const s = data.sentences[index];
        const started = Date.now();
        put(service !== "" ? Say.serviceText(Say.sentence(s.say), withApps(s)) : Say.body(model, Say.sentence(s.say), withApps(s)), answer => {
            if (data.menus !== undefined) {
                firsts.push({sentence: s, answer: answer, ms: Date.now() - started});
            } else {
                times.push(Date.now() - started);
                judge(s, answer);
            }
            index++;
            next();
        });
    }

    // The second request of the sentences over menus, once every first one is answered: those over the same menus one after the other, since a model that has
    // just read them reads only the sentence. The answers are those of one sentence at a time.
    function nextMenus(): void {
        if (firsts.length === 0) {
            finish();
            return;
        }
        const of = f => f.sentence.app + f.sentence.lang;
        const at = Math.max(0, firsts.findIndex(f => of(f) === over));
        const first = firsts.splice(at, 1)[0];
        const s = first.sentence;
        const started = Date.now();
        const lines = Say.looksInMenus(Say.read(first.answer)) ? menuLines(s) : [];
        const judged = second => {
            times.push(first.ms + Date.now() - started);
            judgeMenus(s, first.answer, lines, second);
            nextMenus();
        };
        over = of(first);
        if (lines.length === 0)
            Qt.callLater(judged, "");
        else
            put(Say.menuBody(model, Say.sentence(s.say), lines), judged);
    }

    // Puts one request, then gives its answer.
    function put(body: string, then: var): void {
        if (service !== "") {
            helper.then = then;
            helper.input = body;
            helper.running = true;
            return;
        }
        const request = new XMLHttpRequest();
        request.onreadystatechange = () => {
            if (request.readyState !== XMLHttpRequest.DONE)
                return;
            if (request.status !== 200) {
                console.log("say-score: STOP: " + base + " answered " + request.status + " " + String(request.responseText).slice(0, 300));
                Qt.exit(2);
                return;
            }
            then(JSON.parse(request.responseText).response);
        };
        request.open("POST", base + "/api/generate");
        request.setRequestHeader("Content-Type", "application/json");
        request.send(Ollama.fitted(body, 0));
    }

    // One sentence to the service, as José does it: the helper starts the person's own agent, once for each.
    Process {
        id: helper

        property string input: ""
        property var then: null

        command: [Quickshell.env("SAY_ASK"), root.service]
        stdinEnabled: true
        stdout: StdioCollector {
            id: said
        }
        onStarted: {
            write(input);
            stdinEnabled = false;
        }
        onExited: {
            stdinEnabled = true;
            const events = said.text.split("\n").filter(l => l !== "").map(l => JSON.parse(l));
            const end = events.length > 0 ? events[events.length - 1].end : undefined;
            // An account that is refused or at its limit would count as a hundred misses.
            if (end !== "done") {
                console.log("say-score: STOP: " + root.service + ": " + (end ?? "no answer"));
                Qt.exit(2);
                return;
            }
            const answer = Say.unfenced(events.map(e => e.t ?? "").join(""));
            Qt.callLater(() => helper.then(answer));
        }
    }

    // The menus of the sentence's application, in its language: "View > Show Ruler = on" is a command that is on.
    function menuLines(s: var): var {
        return Say.menuLines(data.menus[s.app][s.lang].map(line => {
            const [names, state] = line.split(" = ");
            const path = names.split(" > ");
            return {label: path[path.length - 1], path: path.slice(0, -1), on: state === undefined ? null : state === "on"};
        }));
    }

    // A command is right when it is one of those the sentence accepts (`want`, by their English names). For what no command does, nothing may be offered. For a thing that
    // is already so (`already`), its command is right too: Search says that running it does the opposite.
    function judgeMenus(s: var, first: string, lines: var, second: string): void {
        const own = data.menus[s.app];
        const name = line => line.split(" = ")[0];
        const listed = Say.read(first);
        const inMenus = lines.length > 0 ? Say.readMenu(second, lines) : listed;
        const said = inMenus.command === undefined && listed.actions !== undefined ? listed : inMenus;
        const got = said.command !== undefined ? own.en.map(name)[own[s.lang].map(name).indexOf(said.command.path.concat([said.command.label]).join(" > "))] : "";
        // An answer of the closed list for something it does not do.
        const taken = said.actions !== undefined;
        const right = said.bad === undefined && !taken && (s.want.indexOf(got) >= 0 || s.want.length === 0 && (got === "" || got === s.already));
        count(s, right, said, got !== "" || taken, said.bad !== undefined ? "refused: " + said.bad : taken ? "the closed list: " + said.actions.map(a => a.action + " " + a.value).join("; ") : got || "nothing",
            s.want.join(" or ") || "nothing");
    }

    function text(step: var): string {
        return [step.action, step.value].concat(step.app !== undefined ? [step.app] : step.window !== undefined ? ["-"] : []).join(" ").replace(/@(en|fr)$/, "");
    }

    function wanted(name: string): string {
        return name === "volume up" ? "volume " + (volume + louder) : name === "volume down" ? "volume " + (volume - louder) : name;
    }

    // The words of a memo are right with a word or three more than what was asked ("that", "to"): the person reads them before they are written. Then they count as asked.
    function memoed(got: string, want: var): string {
        if (!got.startsWith("memo "))
            return got;
        const plain = t => t.toLowerCase().replace(/[\s.,;:!«»"“”]+/g, " ").trim();
        return want.find(w => w.startsWith("memo ") && plain(got).indexOf(plain(w.slice(5))) >= 0 && plain(got).split(" ").length <= plain(w).split(" ").length + 3) ?? got;
    }

    function judge(s: var, answer: string): void {
        const said = Say.read(answer, withApps(s) ? Say.sentence(s.say) : undefined);
        // The ranking keeps what it read of an app by its id and name: "Firefox" is not described the same way in both languages.
        const apps = data.apps[s.lang].map(a => Object.assign({}, a, {id: a.id + "@" + s.lang}));
        const steps = said.actions !== undefined ? Say.steps(said.actions, {apps: apps, front: "f", volume: volume, louder: louder, inApps: withApps(s)}) : [];
        const unknown = steps.filter(r => r.step === undefined);
        // Search runs nothing when one app is not found: the sentence is then missed, but nothing wrong happened.
        const want = s.steps.map(wanted);
        const got = unknown.length > 0 ? [] : steps.map(r => memoed(text(r.step), want));
        const right = unknown.length === 0 && got.slice().sort().join("; ") === want.slice().sort().join("; ") && said.bad === undefined;
        count(s, right, said, got.length > 0, said.bad !== undefined ? "refused: " + said.bad : unknown.length > 0 ? "no app for: " + unknown.map(r => r.word).join(", ") : got.join("; ") || "nothing",
            want.join("; ") || "nothing");
    }

    // `offered`: something was shown that the person could run.
    function count(s: var, right: bool, said: var, offered: bool, note: string, asked: string): void {
        score[s.lang][1]++;
        if (right)
            score[s.lang][0]++;
        if (said.bad !== undefined)
            refusedForm++;
        else if (!right && offered)
            wrongRuns++;
        console.log("say-score: " + (right ? "ok   " : "MISS ") + s.lang + " \"" + s.say + "\"" + (right ? "" : " -> " + note + " (asked: " + asked + ")"));
    }

    function finish(): void {
        times.sort((a, b) => a - b);
        const right = score.en[0] + score.fr[0];
        console.log("say-score: RESULT " + JSON.stringify({model: service !== "" ? service : model, right: right, of: data.sentences.length, en: score.en[0], fr: score.fr[0], wrong: wrongRuns, refused: refusedForm,
            medianMs: times[Math.floor(times.length / 2)], passes: right >= data.pass}));
        Qt.exit(right >= data.pass ? 0 : 1);
    }
}
