#include "request.h"

#include "bounds.h"

#include <QList>

#include <algorithm>
#include <cstring>
#include <utility>

namespace grassfield::phonecamera {

namespace {

bool isTokenCharacter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c != 0 && std::strchr("!#$%&'*+-.^_`|~", c) != nullptr);
}

// A number of at most ten digits, nothing else.
std::optional<qint64> number(const QByteArray &text)
{
    if (text.isEmpty() || text.size() > 10 || !std::all_of(text.cbegin(), text.cend(), [](char c) { return c >= '0' && c <= '9'; }))
        return std::nullopt;
    return text.toLongLong();
}

} // namespace

std::optional<Request> parseRequest(const QByteArray &head)
{
    if (head.size() > limits::kHead)
        return std::nullopt;
    QList<QByteArray> lines;
    for (qsizetype from = 0; from <= head.size();) {
        const qsizetype to = head.indexOf("\r\n", from);
        lines.append(head.mid(from, to < 0 ? -1 : to - from));
        if (to < 0)
            break;
        from = to + 2;
    }
    if (lines.size() > limits::kHeaders + 1)
        return std::nullopt;
    // A bare CR or LF, a NUL, a tab: no line has one here.
    for (const QByteArray &line : std::as_const(lines)) {
        if (std::any_of(line.cbegin(), line.cend(), [](char c) { return uchar(c) < 0x20 || c == 0x7f; }))
            return std::nullopt;
    }

    Request out;
    const QList<QByteArray> first = lines.takeFirst().split(' ');
    if (first.size() != 3 || first.at(2) != "HTTP/1.1" || (first.at(0) != "GET" && first.at(0) != "POST"))
        return std::nullopt;
    out.post = first.at(0) == "POST";
    out.target = first.at(1);
    if (!out.target.startsWith('/') || out.target.size() > 256)
        return std::nullopt;

    bool host = false, length = false, session = false, sequence = false;
    for (const QByteArray &line : std::as_const(lines)) {
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0 || !std::all_of(line.cbegin(), line.cbegin() + colon, isTokenCharacter))
            return std::nullopt; // a folded line begins with a space, which no name has
        const QByteArray name = line.first(colon).toLower();
        const QByteArray value = line.sliced(colon + 1).trimmed();
        const auto once = [](bool &seen) { return !std::exchange(seen, true); };
        if (name == "host") {
            if (!once(host))
                return std::nullopt;
        } else if (name == "content-length") {
            const auto bytes = number(value);
            if (!once(length) || !bytes)
                return std::nullopt;
            out.length = *bytes;
        } else if (name == "transfer-encoding" || name == "upgrade" || name == "expect") {
            return std::nullopt;
        } else if (name == "content-type") {
            out.type = value.split(';').first().trimmed().toLower();
        } else if (name == "x-session") {
            if (!once(session) || value.size() > 128)
                return std::nullopt;
            out.session = value;
        } else if (name == "x-sequence") {
            const auto at = number(value);
            if (!once(sequence) || !at)
                return std::nullopt;
            out.sequence = *at;
        } else if (name == "user-agent") {
            out.agent = value;
        } else if (name == "connection") {
            out.close = value.toLower() == "close";
        }
    }
    if (!host || (out.post && !length) || (!out.post && out.length != 0))
        return std::nullopt;
    return out;
}

} // namespace grassfield::phonecamera
