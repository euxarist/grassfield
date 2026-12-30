#include "links.h"

#include "session.h"

#include <algorithm>

namespace terminal {

namespace {

constexpr qsizetype kShownHost = 48, kShownPath = 64; // characters of the end of a host, and of what follows it, that are shown

bool belongs(QChar c)
{
    if (c.isSpace() || !c.isPrint())
        return false;
    // What RFC 3986 leaves out, and the signs that frame an address in a sentence, a table or a box.
    static const QString outside = QStringLiteral("<>\"`{}|\\^\u2018\u2019\u201C\u201D\u00AB\u00BB\u2502\u2503\u2551");
    return !outside.contains(c);
}

const QStringList schemes = {QStringLiteral("https://"), QStringLiteral("http://"), QStringLiteral("mailto:"), QStringLiteral("file://"),
                             QStringLiteral("ftp://"), QStringLiteral("ssh://"), QStringLiteral("git://"), QStringLiteral("gemini://")};

} // namespace

FoundLink linkAt(const QString &line, qsizetype at)
{
    if (at < 0 || at >= line.size() || !belongs(line.at(at)))
        return {};
    qsizetype left = at, right = at + 1;
    while (left > 0 && belongs(line.at(left - 1)))
        --left;
    while (right < line.size() && belongs(line.at(right)))
        ++right;
    // The last scheme that starts before the character: "(see https://a.b)" and "x=https://a.b" start late.
    qsizetype from = -1, body = 0;
    const QStringView word = QStringView(line).mid(left, right - left);
    for (const QString &s : schemes) {
        const qsizetype i = left + word.lastIndexOf(s, at - left, Qt::CaseInsensitive);
        if (i >= left && i > from && (i == 0 || !line.at(i - 1).isLetterOrNumber())) {
            from = i;
            body = i + s.size();
        }
    }
    if (from < 0 || body >= right)
        return {};
    // Off the end: punctuation, and a closing bracket that nothing in the address opened.
    qsizetype to = right;
    while (to > body) {
        const QChar c = line.at(to - 1);
        if (QStringLiteral(".,;:!?'*_~").contains(c)) {
            --to;
            continue;
        }
        const qsizetype pair = QStringLiteral(")]").indexOf(c);
        if (pair < 0)
            break;
        const QStringView part = QStringView(line).mid(from, to - from);
        if (part.count(c) <= part.count(QStringLiteral("([").at(pair)))
            break;
        --to;
    }
    if (to <= body || at >= to)
        return {};
    return {from, to - from, line.mid(from, to - from)};
}

QList<FoundLink> linksIn(const QString &line)
{
    QList<qsizetype> starts;
    for (const QString &s : schemes) {
        for (qsizetype i = line.indexOf(s, 0, Qt::CaseInsensitive); i >= 0; i = line.indexOf(s, i + s.size(), Qt::CaseInsensitive))
            starts << i;
    }
    std::sort(starts.begin(), starts.end());
    QList<FoundLink> out;
    for (const qsizetype at : std::as_const(starts)) {
        if (const FoundLink found = linkAt(line, at); !found.isNull() && (out.isEmpty() || out.constLast().from != found.from))
            out << found;
    }
    return out;
}

LinkUse linkUse(const QString &address)
{
    const QUrl url(address, QUrl::StrictMode);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid())
        return LinkUse::Copy;
    if ((scheme == QLatin1String("http") || scheme == QLatin1String("https")) && !url.host().isEmpty())
        return LinkUse::Open;
    if (scheme == QLatin1String("mailto") && !url.path().isEmpty())
        return LinkUse::Open;
    if (scheme == QLatin1String("file") && url.path().startsWith(QLatin1Char('/')))
        return LinkUse::Show;
    return LinkUse::Copy;
}

QString linkText(const QString &address)
{
    const QUrl url(address, QUrl::StrictMode);
    // A name before the host (https://bank.example@other.example) is there to be read as the host: it is left out.
    const QString shown = url.isValid() && !url.host().isEmpty() ? url.toString(QUrl::FullyEncoded | QUrl::RemoveUserInfo) : address;
    const QString text = Session::cleanText(shown, 2048);
    // Shortened here, so that the end of the host, which says whose it is, is never what is cut.
    const QString host = url.host(QUrl::FullyEncoded);
    qsizetype keep = kShownPath;
    QString out = text;
    if (const qsizetype at = host.isEmpty() ? -1 : text.indexOf(host, 0, Qt::CaseInsensitive); at >= 0) {
        if (host.size() > kShownHost)
            out.replace(at, host.size() - kShownHost, QStringLiteral("…"));
        keep += at + qMin(host.size(), kShownHost + 1);
    }
    return out.size() > keep ? out.left(keep) + QStringLiteral("…") : out;
}

} // namespace terminal
