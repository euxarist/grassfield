.pragma library

// A text that a program, a network or a device chose, as one plain line for a security prompt (ADR-0035 9-13): the secret sheets
// (security/secret/Prompter.js) and the authorization sheet (security/polkit/AuthDialogModel.qml) use this one, and the bridge does
// the same before (bridges/prompter/src/Text.cpp; tests/security/plain_text_rule.sh compares the tables). Pure.

// Shows nothing itself, changes how the text around it is shown, or is not a character at all: removed. Unicode's
// Default_Ignorable_Code_Point but the Hangul fillers (blankCodePoint), the interlinear annotation marks and the noncharacters.
function removedCodePoint(c) {
    return c === 0x00AD || c === 0x034F || c === 0x061C || c === 0x17B4 || c === 0x17B5 || (c >= 0x180B && c <= 0x180F)
        || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || (c >= 0xFDD0 && c <= 0xFDEF)
        || (c >= 0xFE00 && c <= 0xFE0F) || c === 0xFEFF || (c >= 0xFFF0 && c <= 0xFFFB) || (c >= 0x1BCA0 && c <= 0x1BCA3)
        || (c >= 0x1D173 && c <= 0x1D17A) || (c >= 0xE0000 && c <= 0xE0FFF) || (c & 0xFFFE) === 0xFFFE;
}

// Drawn as an empty place, though none of them is white space (the Hangul fillers, the braille pattern without a dot, the
// Egyptian blanks, the two Gondi signs that only join letters): a space.
function blankCodePoint(c) {
    return c === 0x115F || c === 0x1160 || c === 0x2800 || c === 0x3164 || c === 0xFFA0 || c === 0x11D45 || c === 0x11D97
        || c === 0x13441 || c === 0x13442;
}

// Private use: what is drawn is the font's own affair, and some fonts draw nothing. Read as U+FFFD, which is always drawn.
function privateCodePoint(c) {
    return (c >= 0xE000 && c <= 0xF8FF) || (c >= 0xF0000 && c <= 0xFFFFD) || (c >= 0x100000 && c <= 0x10FFFD);
}

// Control characters, DEL, C1, the line and paragraph separators and Qt's white space (QChar::isSpace: tab to carriage
// return, U+0085, U+00A0 and the Zs, Zl and Zp separators): one space between words, none at either end.
function spaceCodePoint(c) {
    return c < 0x20 || (c >= 0x7F && c <= 0x9F) || c === 0x20 || c === 0xA0 || c === 0x1680 || (c >= 0x2000 && c <= 0x200A)
        || c === 0x2028 || c === 0x2029 || c === 0x202F || c === 0x205F || c === 0x3000 || blankCodePoint(c);
}

// What an emoji sequence is made of, and the scripts whose letters change with a joiner beside them. Qt's JavaScript has no
// Unicode categories: a digit or a sign of these scripts counts here, not in the bridge, so the shell keeps every joiner the
// bridge kept.
function symbolCodePoint(c) {
    return (c >= 0x2190 && c <= 0x2BFF && c !== 0x2800) || (c >= 0x1F000 && c <= 0x1FAFF);
}
function shapedCodePoint(c) {
    return (c >= 0x0600 && c <= 0x109F) || (c >= 0x1780 && c <= 0x1CFF) || (c >= 0xA800 && c <= 0xAAFF) || (c >= 0x11000 && c <= 0x11FFF);
}
function joinableCodePoint(c) {
    return symbolCodePoint(c) || (shapedCodePoint(c) && !removedCodePoint(c) && !blankCodePoint(c));
}

// At most `cap` UTF-16 code units, the ellipsis included; "" for what is not a string. Unpaired surrogates become U+FFFD; the
// cut never splits a pair and drops the spaces and joiners before the ellipsis. A joiner stays between two signs or two letters
// of a script that needs it, U+FE0E and U+FE0F right after the sign they change.
function flatten(text, cap) {
    if (typeof text !== "string" || !(cap > 0))
        return "";
    let out = "";
    let pendingSpace = false;
    let last = 0;
    for (let i = 0; i < text.length && out.length <= cap + 2; i++) {
        let c = text.charCodeAt(i);
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.length && text.charCodeAt(i + 1) >= 0xDC00 && text.charCodeAt(i + 1) <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (text.charCodeAt(i + 1) - 0xDC00);
            i++;
        } else if (c >= 0xD800 && c <= 0xDFFF) {
            c = 0xFFFD;
        }
        if (privateCodePoint(c))
            c = 0xFFFD;
        if (spaceCodePoint(c)) {
            pendingSpace = out.length > 0;
            continue;
        }
        const presentation = c === 0xFE0E || c === 0xFE0F;
        if (c === 0x200C || c === 0x200D) {
            const next = i + 1 < text.length ? text.codePointAt(i + 1) : 0;
            if (pendingSpace || !(joinableCodePoint(last) || last === 0xFE0E || last === 0xFE0F) || !joinableCodePoint(next))
                continue;
        } else if (presentation ? pendingSpace || !symbolCodePoint(last) : removedCodePoint(c)) {
            continue;
        }
        if (pendingSpace) {
            out += " ";
            pendingSpace = false;
        }
        out += String.fromCodePoint(c);
        last = c;
    }
    if (out.length <= cap)
        return out;
    let cut = cap - 1;
    if (cut > 0 && out.charCodeAt(cut - 1) >= 0xD800 && out.charCodeAt(cut - 1) <= 0xDBFF)
        cut--;
    out = out.slice(0, cut);
    while (out.length > 0 && [0x20, 0x200C, 0x200D].indexOf(out.charCodeAt(out.length - 1)) >= 0)
        out = out.slice(0, -1);
    return out + "\u2026";
}

// A name in a sentence of Grassfield's, between Grassfield's quotation marks: its own become an apostrophe, so it never seems to
// end before it does. The marks of every language, the signs drawn like them, and two or more apostrophes or angle brackets in a row.
function inQuotes(name) {
    const marks = /["\u00ab\u00bb\u02ba\u02dd\u02ee\u05f4\u201c-\u201f\u2033\u2034\u2036\u2037\u2039\u203a\u2057\u226a\u226b\u275d-\u2760\u276e-\u2771\u27ea\u27eb\u2aa1\u2aa2\u2e42\u3003\u300a\u300b\u301d-\u301f\uff02]|\ud83d[\ude76-\ude78]/g;
    return String(name).replace(marks, "'").replace(/['`\u00b4\u02b9\u02bb-\u02bf\u02c8\u02ca\u02cb\u0374\u0384\u055a\u05f3\u1fbd\u1fbf\u1fef\u1ffd\u1ffe\u2018-\u201b\u2032\u2035\u275b\u275c\uff07]{2,}|[<>\u2329\u232a\u27e8\u27e9\u3008\u3009]{2,}/g, "'");
}

// The path of a program that is about to run, as one plain line: a sign that flatten() would take out, or read as a space, shows as
// U+FFFD instead, and so does a second space. Without it, the line could be the path of another file.
function pathLine(path, cap) {
    let out = "";
    let last = 0;
    for (const s of String(path)) {
        const c = s.codePointAt(0);
        const plain = c === 0x20 ? last !== 0x20 : !spaceCodePoint(c) && !removedCodePoint(c);
        out += plain ? s : "\ufffd";
        last = plain ? c : 0xFFFD;
    }
    return flatten(last === 0x20 ? out.slice(0, -1) + "\ufffd" : out, cap);
}
