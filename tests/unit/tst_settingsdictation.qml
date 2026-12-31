import QtQuick
import QtTest
import "../../apps/settings/qml/Dictation.js" as Dictation

// Keyboard > Dictation in another language than English (docs/specs/settings.md): what Voxtype's file says, what stands in the way, then the page's
// two steps over a fake backend, in French.
TestCase {
    id: testCase
    name: "SettingsDictation"
    width: 700
    height: 900
    visible: true
    when: windowShown

    // The lines of the file Omarchy 4.5 installs that count here.
    readonly property string omarchys: "state_file = \"auto\"\n[hotkey]\nenabled = false\n\n[whisper]\n# .en models are English-only\nmodel = \"base.en\"\n\nlanguage = \"en\"\ntranslate = false\n"
        + "[output]\nmode = \"type\"\n[output.notification]\non_transcription = false\n"

    function test_spoken_data() {
        return [
            {tag: "French", locale: "fr_FR", code: "fr"},
            {tag: "Canadian French", locale: "fr_CA.UTF-8", code: "fr"},
            {tag: "a tag of the web", locale: "pt-BR", code: "pt"},
            {tag: "Norwegian", locale: "nb_NO", code: "no"},
            {tag: "English", locale: "en_GB", code: ""},
            {tag: "none", locale: "C", code: ""},
            {tag: "not Whisper's", locale: "kab_DZ", code: ""},
            {tag: "nothing", locale: undefined, code: ""}
        ];
    }

    function test_spoken(data) {
        compare(Dictation.spoken(data.locale), data.code);
    }

    function test_missing_data() {
        const o = testCase.omarchys;
        return [
            {tag: "Omarchy's own", text: o, missing: "model"},
            {tag: "no file: Voxtype's defaults", text: "", missing: "model"},
            {tag: "an English file of one's own", text: "[whisper]\nmodel = '/m/ggml-small.en-q5_1.bin'\n", missing: "model"},
            {tag: "a model of all languages, still told English", text: o.replace("base.en", "base"), missing: "language"},
            {tag: "the same, told by default", text: "[whisper]\nmodel = \"large-v3-turbo\"\n", missing: "language"},
            {tag: "told French", text: o.replace("base.en", "small").replace("\"en\"", "\"fr\" # mine"), missing: ""},
            {tag: "told several", text: o.replace("base.en", "small").replace("\"en\"", "[ \"en\", \"fr\" ]"), missing: ""},
            {tag: "told others", text: o.replace("base.en", "small").replace("\"en\"", "[\"en\", \"de\",]"), missing: "language"},
            {tag: "listens for any", text: o.replace("base.en", "small").replace("\"en\"", "'auto'"), missing: ""},
            {tag: "a folder that ends in .en", text: "[whisper]\nmodel = \"/m.en/ggml-small.bin\"\nlanguage = \"fr\"\n", missing: ""},
            // Nothing is said of what is not known.
            {tag: "another engine", text: "engine = \"parakeet\"\n" + o, missing: ""},
            {tag: "Whisper by its name", text: "engine = \"whisper\"\n" + o, missing: "model"},
            {tag: "a server's model", text: o.replace("[whisper]", "[whisper]\nbackend = \"remote\""), missing: ""},
            {tag: "the command line's Whisper", text: o.replace("[whisper]", "[whisper]\nbackend = \"cli\""), missing: "model"},
            {tag: "one setup of two", text: o + "[dictation]\nsource = \"cloud\"\n", missing: ""},
            {tag: "a form that is not read", text: "[whisper]\nmodel = \"\"\"base.en\"\"\"\n", missing: ""},
            {tag: "a list on several lines", text: "[whisper]\nmodel = \"small\"\nlanguage = [\n\"en\",\n\"fr\"]\n", missing: ""},
            {tag: "the same words in another section", text: "[whisper]\nmodel = \"small\"\nlanguage = \"fr\"\n[parakeet]\nmodel = \"x.en\"\nlanguage = \"en\"\n", missing: ""}
        ];
    }

    function test_missing(data) {
        compare(Dictation.missing(Dictation.read(data.text), "fr"), data.missing);
        compare(Dictation.missing(Dictation.read(data.text), ""), "", "nothing in English");
    }

    Component {
        id: fakeBackend
        QtObject {
            signal fileChanged(string path)
            signal finished(string tag, bool ok, string output)
            property string configFile: "/home/u/.config/grassfield/grassfield.json"
            property string xdgConfigDir: "/home/u/.config"
            property string homeDir: "/home/u"
            property string bindingsFile: "/nowhere/bindings.lua"
            property string entryLanguage: "fr_FR"
            property var commands: ["voxtype"]
            property var files: ({})
            property var acts: []
            function watch(path: string): bool {
                return true;
            }
            function query(argv: var, tag: string): void {
            }
            function readOnlyQuery(argv: var, tag: string): void {
            }
            function hasCommand(name: string): bool {
                return commands.indexOf(name) >= 0;
            }
            function readText(path: string): var {
                return {exists: files[path] !== undefined, ok: files[path] !== undefined, text: files[path] ?? ""};
            }
            function act(what: string, argv: var, tag: string, ms: int): bool {
                acts.push(argv.join(" "));
                return true;
            }
        }
    }

    Component {
        id: fakeStore
        QtObject {
            function value(key: string): var {
                return key === "keyboard.dictation" ? true : "automatic";
            }
            function set(key: string, value: var): void {
            }
        }
    }

    function page(given: var): var {
        const backend = createTemporaryObject(fakeBackend, testCase, given);
        const comp = Qt.createComponent(Qt.resolvedUrl("../../apps/settings/qml/KeyboardPage.qml"));
        compare(comp.status, Component.Ready, comp.errorString());
        return createTemporaryObject(comp, testCase, {backend: backend, store: createTemporaryObject(fakeStore, testCase), width: 700, height: 900});
    }

    // The visible texts of `item`, one string.
    function texts(item: var): string {
        if (!item || item.visible === false)
            return "";
        const own = typeof item.text === "string" ? item.text : "";
        return [own].concat(Array.from(item.children ?? []).map(testCase.texts)).filter(t => t !== "").join("\n");
    }

    function button(item: var, text: string): var {
        if (!item || item.visible === false)
            return null;
        if (item.text === text && typeof item.clicked === "function")
            return item;
        for (const c of item.children ?? []) {
            const found = testCase.button(c, text);
            if (found !== null)
                return found;
        }
        return null;
    }

    readonly property string file: "/home/u/.config/voxtype/config.toml"

    function test_theTwoSteps() {
        const p = testCase.page({files: ({[testCase.file]: testCase.omarchys})}), b = p.backend;
        compare(p.speechMissing, "model");
        verify(testCase.texts(p).indexOf("The one in use understands English only. For français, choose one whose name does not end in “.en”.") >= 0);
        compare(testCase.button(p, "Dictate in français"), null, "one step at a time");
        // A model of all languages was chosen in Voxtype's window, and Settings is in front again.
        b.files[testCase.file] = testCase.omarchys.replace("base.en", "small");
        p.readSpeech();
        compare(p.speechMissing, "language");
        verify(testCase.texts(p).indexOf("understands English only") < 0);
        const set = testCase.button(p, "Dictate in français");
        verify(set !== null);
        set.clicked();
        compare(b.acts, ["voxtype config set whisper.language fr"], "the restart waits for the file");
        b.files[testCase.file] = b.files[testCase.file].replace("\"en\"", "\"fr\"");
        b.finished("dictation.language", true, "");
        compare(b.acts, ["voxtype config set whisper.language fr", "systemctl --user try-restart voxtype.service"]);
        compare(p.speechMissing, "");
        b.finished("dictation.restart", true, "");
        verify(!p.speechFailed);
        compare(testCase.button(p, "Dictate in français"), null);
    }

    function test_aFailureIsSaid_data() {
        return [
            {tag: "Voxtype refused", ok: false, written: false, restart: true, acts: 1},
            {tag: "Voxtype said yes and wrote nothing", ok: true, written: false, restart: true, acts: 1},
            {tag: "it did not start again", ok: true, written: true, restart: false, acts: 2}
        ];
    }

    function test_aFailureIsSaid(data) {
        const p = testCase.page({files: ({[testCase.file]: testCase.omarchys.replace("base.en", "small")})}), b = p.backend;
        p.dictateInSpoken();
        if (data.written)
            b.files[testCase.file] = b.files[testCase.file].replace("\"en\"", "\"fr\"");
        b.finished("dictation.language", data.ok, "");
        if (data.acts === 2)
            b.finished("dictation.restart", data.restart, "");
        compare(b.acts.length, data.acts);
        verify(p.speechFailed);
        verify(testCase.texts(p).indexOf("Dictation could not be set to français.") >= 0);
    }

    function test_theSystemsFile() {
        const p = testCase.page({files: ({"/etc/voxtype/config.toml": "[whisper]\nmodel = \"small\"\nlanguage = \"auto\"\n"})});
        compare(p.speechMissing, "");
        p.backend.files[testCase.file] = "";
        p.readSpeech();
        compare(p.speechMissing, "model", "the person's own file comes first, with Voxtype's defaults for what it leaves out");
    }

    function test_inEnglishNothingIsSaid() {
        const p = testCase.page({entryLanguage: "en_US", files: ({[testCase.file]: testCase.omarchys})});
        compare(p.speechMissing, "");
        verify(testCase.texts(p).indexOf("English only") < 0);
    }

    function test_tool_data() {
        return [
            {tag: "Omarchy 4.6's default", text: "superwhisper\n", there: ["superwhisper"], tool: "superwhisper", name: "Superwhisper"},
            {tag: "Hex beside Voxtype", text: "hex\n", there: ["hex", "voxtype"], tool: "hex", name: "Hex"},
            {tag: "chosen, then removed", text: "superwhisper\n", there: ["voxtype"], tool: "voxtype", name: "Voxtype"},
            {tag: "chosen, removed, and nothing else", text: "superwhisper\n", there: [], tool: "", name: ""},
            {tag: "no choice: Omarchy 4.0.6", text: "", there: ["voxtype"], tool: "voxtype", name: "Voxtype"},
            {tag: "one that is not known here", text: "murmur-2", there: ["murmur-2"], tool: "murmur-2", name: "murmur-2"},
            {tag: "not a name", text: "../bin/sh\n", there: ["../bin/sh", "voxtype"], tool: "voxtype", name: "Voxtype"},
            {tag: "two words", text: "hex now\n", there: ["hex"], tool: "", name: ""}
        ];
    }

    function test_tool(data) {
        const tool = Dictation.tool(data.text, name => data.there.indexOf(name) >= 0);
        compare(tool, data.tool);
        compare(Dictation.toolName(tool), data.name);
    }

    function test_anotherTool() {
        const p = testCase.page({commands: ["superwhisper"], files: ({"/home/u/.config/omarchy/defaults/dictation": "superwhisper\n"})}), shown = testCase.texts(p);
        verify(shown.indexOf("With Superwhisper, chosen in Omarchy") >= 0, shown);
        verify(shown.indexOf("Dictation needs Voxtype") < 0);
        verify(shown.indexOf("Speech is recognised on this computer") < 0, "nothing is promised for a tool that also works with services");
        verify(shown.indexOf("Super+Ctrl+X") >= 0, "its shortcut is shown");
        for (const own of ["Set Up…", "Speech Model…", "Remove…"])
            compare(testCase.button(p, own), null, own + " is Voxtype's");
        // It was removed while Settings was behind.
        p.backend.commands = [];
        p.tool = p.dictationTool();
        verify(testCase.button(p, "Set Up…") !== null);
    }

    function test_beforeItIsInstalled() {
        const p = testCase.page({commands: []});
        compare(p.speechMissing, "");
        verify(testCase.texts(p).indexOf("a speech model that understands English only: for français, choose another one here afterwards.") >= 0);
    }
}
