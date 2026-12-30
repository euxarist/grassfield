.pragma library

// An answer as it is read aloud (ADR-0113 D-10; docs/specs/jose.md section 8). Pure: Aloud.qml gives the lines to the voice, one after the other.

// Longer than this, a sentence is cut where it breathes: what is being said when the person asks for silence is short.
const MAX_LINE = 400;

// The words of a line, without the signs that lay it out.
function _plain(line) {
    return line
        .replace(/!?\[([^\]]*)\]\([^)]*\)/g, "$1")
        // An address is said by its site.
        .replace(/\bhttps?:\/\/(?:www\.)?([^\s\/)>\]]+)[^\s)>\]]*/gi, "$1")
        .replace(/^\s*(?:#{1,6}|>+|[-*+\u2022])\s+/, "")
        .replace(/`+/g, "")
        .replace(/(\*\*|__)(?=\S)(.*?\S)\1/g, "$2")
        .replace(/(^|[\s(])[*_](?=\S)([^*_]*\S)[*_](?=$|[\s.,;:!?)])/g, "$1$2")
        .replace(/^\s*\|?[\s:|-]+\|?\s*$/, "")
        .replace(/\s*\|\s*/g, ", ").replace(/^, |, $/g, "")
        .replace(/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u2028-\u202e\u2066-\u2069\ufeff]+/g, " ")
        .replace(/\s+/g, " ")
        .trim();
}

// A letter or a digit, of any script (this engine has no \p{L}).
function _said(c) {
    return /\d/.test(c) || c.toLowerCase() !== c.toUpperCase() || c.charCodeAt(0) >= 0x0590 && !/[\u2000-\u206f\u2190-\u2bff\u3000-\u3020]/.test(c);
}

// Without what stands before its first word, but for one sign that belongs to it: a bracket, a quote, a minus.
function _fromWord(line) {
    const at = Array.from(line).findIndex(_said);
    const before = Array.from(line).slice(0, Math.max(0, at)).join("");
    return at < 0 ? "" : /^(?:[(\[+\u2212-]|["'\u201c\u2018]|\u00ab\s*)$/.test(before) ? line : line.slice(before.length);
}

// `text` in sentences, each a line of its own. Code is not read: it is on the screen. No line begins with a sign: "!-!" would be an order to the voice system, not words.
function lines(text) {
    const out = [];
    let code = "";
    for (const raw of String(text).split("\n")) {
        const fence = /^\s*(```|~~~)/.exec(raw);
        if (fence !== null && (code === "" || code === fence[1])) {
            code = code === "" ? fence[1] : "";
            continue;
        }
        if (code !== "")
            continue;
        for (const sentence of _plain(raw).replace(/([.!?\u2026](?:\s?\u00bb|["\u201d)])?)\s+(?=\S)/g, "$1\n").split("\n")) {
            // The number of a list is no sentence.
            const joined = out.length > 0 && /^\d+\.$/.test(out[out.length - 1]) ? out.pop() + " " + sentence : sentence;
            let left = joined;
            while (left.length > MAX_LINE) {
                const near = left.slice(0, MAX_LINE);
                const at = Math.max(near.lastIndexOf(", "), near.lastIndexOf("; "), near.lastIndexOf(": "));
                const cut = at > MAX_LINE / 4 ? at + 1 : near.lastIndexOf(" ") > 0 ? near.lastIndexOf(" ") : MAX_LINE;
                out.push(left.slice(0, cut));
                left = left.slice(cut);
            }
            out.push(left);
        }
    }
    return out.map(l => _fromWord(l.trim())).filter(l => l !== "");
}
