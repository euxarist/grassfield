#include "phonelogic.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

namespace phone {

namespace {

// More than this is not the service's answer.
constexpr qsizetype kMaxAnswer = 256 * 1024;
constexpr int kMaxLines = 16;
constexpr int kMaxPeople = 5;

QString plain(const QString &text, int most)
{
    static const QRegularExpression control(QStringLiteral("[\\p{Cc}\\x{200b}\\x{200e}\\x{200f}\\x{202a}-\\x{202e}\\x{2066}-\\x{2069}]"));
    QString out = text;
    return out.replace(control, QStringLiteral(" ")).simplified().left(most);
}

QString digits(const QString &text)
{
    QString out;
    for (const QChar c : text) {
        if (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            out += c;
    }
    return out;
}

// The nearer to a call, the higher.
int rank(const Line &line)
{
    static const QStringList links{QStringLiteral("away"), QStringLiteral("closed"), QStringLiteral("opening"), QStringLiteral("open")};
    return line.allowed ? 1 + int(links.indexOf(line.link)) : 0;
}

} // namespace

QList<Line> linesOf(const QByteArray &state)
{
    const QJsonObject root = state.size() <= kMaxAnswer ? QJsonDocument::fromJson(state).object() : QJsonObject();
    QList<Line> out;
    if (root.value(QLatin1String("version")).toInt() != 1)
        return out;
    const QJsonArray phones = root.value(QLatin1String("phones")).toArray();
    for (const QJsonValue &value : phones) {
        const QJsonObject o = value.toObject();
        Line line{o.value(QLatin1String("address")).toString(), plain(o.value(QLatin1String("name")).toString(), 128), o.value(QLatin1String("calls")).toBool(),
                  o.value(QLatin1String("link")).toString(), o.value(QLatin1String("names")).toBool(true)};
        if (line.address.isEmpty() || line.name.isEmpty())
            continue;
        if (line.link != QLatin1String("open") && line.link != QLatin1String("opening") && line.link != QLatin1String("closed"))
            line.link = QStringLiteral("away");
        out.append(line);
        if (out.size() == kMaxLines)
            break;
    }
    std::sort(out.begin(), out.end(), [](const Line &a, const Line &b) {
        const int order = a.name.localeAwareCompare(b.name);
        return order != 0 ? order < 0 : a.address < b.address;
    });
    return out;
}

QList<Person> peopleOf(const QByteArray &people)
{
    const QJsonArray list = people.size() <= kMaxAnswer ? QJsonDocument::fromJson(people).array() : QJsonArray();
    QList<Person> out;
    for (const QJsonValue &value : list) {
        const QJsonObject o = value.toObject();
        const Person person{plain(o.value(QLatin1String("name")).toString(), 128), callable(o.value(QLatin1String("number")).toString()), o.value(QLatin1String("phone")).toString()};
        if (person.name.isEmpty() || person.number.isEmpty() || person.phone.isEmpty())
            continue;
        out.append(person);
        if (out.size() == kMaxPeople)
            break;
    }
    return out;
}

const Line *speaksOf(const QList<Line> &lines)
{
    const auto best = std::max_element(lines.cbegin(), lines.cend(), [](const Line &a, const Line &b) { return rank(a) < rank(b); });
    return best == lines.cend() ? nullptr : &*best;
}

QString stateOf(const QList<Line> &lines, bool on)
{
    if (!on)
        return QStringLiteral("off");
    const Line *line = speaksOf(lines);
    if (!line)
        return QStringLiteral("none");
    return !line->allowed ? QStringLiteral("refused") : line->link == QLatin1String("open") ? QStringLiteral("ready") : line->link;
}

QString callable(const QString &typed)
{
    static const QRegularExpression form(QRegularExpression::anchoredPattern(QStringLiteral("\\s*\\+?[0-9\\s./()\u2010-\u2013-]{2,40}")), QRegularExpression::UseUnicodePropertiesOption);
    const QString own = digits(typed);
    const bool length = (own.size() >= 3 && own.size() <= 17) || (own.size() == 2 && own.startsWith(QLatin1Char('1')));
    return form.match(typed).hasMatch() && length ? typed.simplified() : QString();
}

bool isDigits(const QString &typed)
{
    static const QRegularExpression form(QRegularExpression::anchoredPattern(QStringLiteral("[0-9\\s+*#./()\u2010-\u2013-]*")), QRegularExpression::UseUnicodePropertiesOption);
    return form.match(typed).hasMatch();
}

bool sameNumber(const QString &a, const QString &b)
{
    constexpr int kTail = 9;
    const QString x = digits(a), y = digits(b);
    if (x.isEmpty() || y.isEmpty())
        return false;
    return x == y || (std::min(x.size(), y.size()) >= 7 && (x.right(kTail).endsWith(y.right(kTail)) || y.right(kTail).endsWith(x.right(kTail))));
}

} // namespace phone
