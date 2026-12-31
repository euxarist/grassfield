#pragma once

// Text a secret sheet shows that does not come from Grassfield: the caller's title, message, description, warning and
// labels, a desktop entry's name, an executable's path (ADR-0035 D-9: plain text, flattened and capped, under the fixed
// rows). Pure logic (QtCore only), unit-tested in tests/unit/prompter/.

#include <QString>

namespace gf::prompter {

    namespace caps {
        inline constexpr int kTitle       = 128;  // UTF-16 code units, the ellipsis included
        inline constexpr int kMessage     = 256;
        inline constexpr int kDescription = 1024;
        inline constexpr int kWarning     = 256;
        inline constexpr int kChoice      = 128;  // the check box's label
        inline constexpr int kButton      = 32;   // continue and cancel labels
        inline constexpr int kName        = 128;  // a desktop entry's Name
        inline constexpr int kIcon        = 256;  // a desktop entry's Icon (a theme name or an absolute path)
        inline constexpr int kDesktopId   = 256;
        inline constexpr int kPath        = 512;  // an executable's path
    } // namespace caps

    // One line of plain text, at most `cap` UTF-16 code units:
    // - C0 and C1 control characters (tab, line feed and carriage return included), DEL, the line and paragraph separators
    //   U+2028 and U+2029, and the characters drawn as an empty place (the Hangul fillers U+115F, U+1160, U+3164 and U+FFA0, the
    //   braille blank U+2800, the Egyptian blanks U+13441 and U+13442) become spaces: a name made of them is an empty name;
    // - characters that show nothing themselves are removed: Unicode's Default_Ignorable_Code_Point (bidirectional marks,
    //   embeddings, overrides and isolates, zero-width and invisible formatting characters, variation selectors, tag characters),
    //   interlinear annotation (U+FFF9-U+FFFB) and noncharacters. Two stay where they do something: a joiner (U+200C, U+200D)
    //   between two emoji or two letters or marks of a script that needs it (Persian, Arabic, Indic: B-19), and U+FE0E or
    //   U+FE0F right after the sign it changes;
    // - an unpaired surrogate and a private use character (its drawing is the font's own, and may be nothing) become U+FFFD;
    // - every run of white space becomes one space, and the ends are trimmed;
    // - text longer than `cap` is cut on a code point boundary and ends with the ellipsis U+2026, the whole within `cap`.
    QString flatten(const QString& text, int cap);

    // flatten() of UTF-8 bytes (invalid sequences become U+FFFD); nullptr reads as empty.
    QString flattenUtf8(const char* text, int cap);

} // namespace gf::prompter
