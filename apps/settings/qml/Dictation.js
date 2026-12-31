.pragma library

// Keyboard > Dictation: which tool dictates (docs/specs/settings.md). Omarchy 4.5 and later keep the chosen one by its program's name in one line of
// `omarchy/defaults/dictation`; before, and when that program is not there, it is Voxtype. `has`: whether a program is installed. "" for none.
function tool(text, has) {
    const chosen = /^([a-z0-9][a-z0-9-]*)\s*(?:\n|$)/.exec(String(text || ""));
    return chosen !== null && has(chosen[1]) ? chosen[1] : has("voxtype") ? "voxtype" : "";
}

// The name its makers give it; the program's own for one that is not known here.
const NAMES = {voxtype: "Voxtype", superwhisper: "Superwhisper", hex: "Hex"};

function toolName(tool) {
    return Object.prototype.hasOwnProperty.call(NAMES, tool) ? NAMES[tool] : tool;
}

// Keyboard > Dictation in another language than English (docs/specs/settings.md). Omarchy installs Voxtype with a speech model that understands
// English only and a file that says "en". This reads that file, and says which of the two stands in the way. Pure: the page reads and runs.

// What Whisper, Voxtype's engine, understands (its own codes).
const LANGUAGES = ("af am ar as az ba be bg bn bo br bs ca cs cy da de el en es et eu fa fi fo fr gl gu ha haw he hi hr ht hu hy id is it ja jw ka kk km kn "
    + "ko la lb ln lo lt lv mg mi mk ml mn mr ms mt my ne nl nn no oc pa pl ps pt ro ru sa sd si sk sl sn so sq sr su sv sw ta te tg th tk tl tr tt uk ur uz "
    + "vi yi yo yue zh").split(" ");

// The code of the session's language ("fr_FR" gives "fr"), "" for English and for one that Whisper does not know: there is nothing to say then.
function spoken(locale) {
    const code = String(locale || "").split(/[_.@-]/)[0].toLowerCase(), known = code === "nb" ? "no" : code;
    return known !== "en" && LANGUAGES.indexOf(known) >= 0 ? known : "";
}

// {model, languages} of Voxtype's file, with its own defaults for what the file leaves out; null when the speech is not Whisper's on this
// computer, or when the file writes one of these in a form that is not read here: nothing is said of what is not known.
function read(text) {
    const found = {model: "base.en", languages: ["en"]};
    let section = "";
    for (const raw of String(text || "").split("\n")) {
        const line = raw.trim();
        const head = /^\[\s*([^\[\]]+?)\s*\]\s*(?:#.*)?$/.exec(line);
        if (head !== null) {
            section = head[1];
            // One setup of this computer and one of a service: which of them is in use is not in this file alone.
            if (section === "dictation")
                return null;
            continue;
        }
        const set = /^([A-Za-z0-9_.-]+)\s*=\s*(.*)$/.exec(line);
        if (set === null)
            continue;
        const key = section === "" ? set[1] : section + "." + set[1];
        const words = /^(?:"[^"\\]*"|'[^']*'|\[\s*(?:(?:"[^"\\]*"|'[^']*')\s*,?\s*)+\])\s*(?:#.*)?$/.test(set[2])
            ? set[2].replace(/\]\s*#.*$|(["'])\s*#[^"'\]]*$/, "$1").match(/"[^"]*"|'[^']*'/g).map(w => w.slice(1, -1)) : null;
        // Another engine, or a server that does the work, has other models and other rules.
        if (key === "engine" && words?.[0] !== "whisper" || (key === "whisper.backend" || key === "whisper.mode") && words?.[0] !== "local" && words?.[0] !== "cli"
                || key.startsWith("dictation."))
            return null;
        if (key === "whisper.model" || key === "whisper.language") {
            if (words === null || key === "whisper.model" && words.length !== 1)
                return null;
            if (key === "whisper.model")
                found.model = words[0];
            else
                found.languages = words;
        }
    }
    return found;
}

// What stands between this file and dictating in `code`: "model" (it understands English only), "language" (it is told another one), "" for nothing.
function missing(found, code) {
    if (found === null || code === "")
        return "";
    // Whisper's names: "base.en", "ggml-base.en.bin", "ggml-base.en-q5_1.bin".
    if (/\.en(?:[-.][^\/]*)?$/.test(found.model))
        return "model";
    return found.languages.indexOf("auto") >= 0 || found.languages.indexOf(code) >= 0 ? "" : "language";
}

// Voxtype's own command for its file, then the restart it asks for (systemguard.cpp isAllowedAction).
function languageArgv(code) {
    return ["voxtype", "config", "set", "whisper.language", code];
}

const RESTART = ["systemctl", "--user", "try-restart", "voxtype.service"];
