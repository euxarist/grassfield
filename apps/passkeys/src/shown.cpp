#include "shown.h"

#include <QList>

namespace grassfield::passkeys {

namespace {

// Letters and signs by their category, and drawn as nothing: the fillers of Hangul, the empty Braille pattern. A name made of them would be a
// name that nobody sees.
bool isBlank(char32_t c)
{
    return c == 0x115f || c == 0x1160 || c == 0x2800 || c == 0x3164 || c == 0xffa0;
}

} // namespace

QString shownText(const std::string &text, qsizetype longest)
{
    const QString given = QString::fromStdString(text);
    QString out;
    bool space = false;
    qsizetype count = 0;
    for (const char32_t c : given.toUcs4()) {
        if (isBlank(c)) {
            space = true;
            continue;
        }
        switch (QChar::category(c)) {
        case QChar::Other_Control:
        case QChar::Separator_Line:
        case QChar::Separator_Paragraph:
        case QChar::Separator_Space:
            space = true;
            continue;
        case QChar::Other_Format:
        case QChar::Other_Surrogate:
        case QChar::Other_PrivateUse:
        case QChar::Other_NotAssigned:
            continue;
        default:
            break;
        }
        // A tower of accents would cover the lines above: two at most on one letter are kept.
        const bool mark = QChar::category(c) == QChar::Mark_NonSpacing || QChar::category(c) == QChar::Mark_Enclosing;
        if (mark && (out.isEmpty() || (out.size() >= 2 && out.at(out.size() - 1).isMark() && out.at(out.size() - 2).isMark())))
            continue;
        if (space && !out.isEmpty()) {
            out += QLatin1Char(' ');
            ++count;
        }
        space = false;
        if (count >= longest - 1 && !mark) {
            out += QChar(0x2026);
            break;
        }
        out += QString::fromUcs4(&c, 1);
        ++count;
    }
    return out;
}

QString accountLine(const Account &account)
{
    if (const QString title = shownText(account.title); !title.isEmpty())
        return title;
    const QString name = shownText(account.name);
    const QString display = shownText(account.displayName);
    if (name.isEmpty() || display.isEmpty() || name == display)
        return name.isEmpty() ? display : name;
    return QStringLiteral("%1 (%2)").arg(name, display);
}

} // namespace grassfield::passkeys
