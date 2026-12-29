#include "logic.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cstring>

namespace grassfield::backup {

namespace {

const QString kAlphabet = QStringLiteral("0123456789ABCDEFGHJKMNPQRSTVWXYZ"); // no I, L, O, U

QString grouped(const QString &raw)
{
    QStringList groups;
    for (int i = 0; i < raw.size(); i += 5)
        groups << raw.mid(i, 5);
    return groups.join(QLatin1Char('-'));
}

qint64 number(const QJsonObject &o, const char *key)
{
    const double v = o.value(QLatin1String(key)).toDouble();
    return v > 0 && v < 9e15 ? qint64(v) : 0;
}

QString text(const QJsonObject &o, const char *key, int max = 4096)
{
    const QString v = o.value(QLatin1String(key)).toString();
    return v.size() <= max && !v.contains(QChar(0)) ? v : QString();
}

bool matches(const QString &value, const char *pattern)
{
    return QRegularExpression(QRegularExpression::anchoredPattern(QLatin1String(pattern))).match(value).hasMatch();
}

QString bracketed(const QString &host)
{
    return host.contains(QLatin1Char(':')) ? QLatin1Char('[') + host + QLatin1Char(']') : host;
}

bool isHost(const QString &host)
{
    // Never something ssh or rclone could read as an option.
    return matches(host, "[A-Za-z0-9]([A-Za-z0-9.-]{0,251}[A-Za-z0-9])?") || matches(host, "[0-9A-Fa-f:]{2,45}");
}

// The name of an account on a server: anything a person may have, in one line.
bool isAccount(const QString &name)
{
    return !name.isEmpty() && name.size() <= 256 && std::none_of(name.begin(), name.end(), [](QChar c) {
        return c.category() == QChar::Other_Control || c.category() == QChar::Other_Format || c.category() == QChar::Separator_Line || c.category() == QChar::Separator_Paragraph;
    });
}

// A name of rclone's own settings: its rule, without the spaces at the ends and never a leading "-", "." or ":" (an option, a place on
// this computer, a remote made on the spot).
bool isRemoteName(const QString &name)
{
    static const QRegularExpression rule(QRegularExpression::anchoredPattern(QStringLiteral("[\\p{L}\\p{N}_][\\p{L}\\p{N}_.+@ -]{0,126}")));
    return rule.match(name).hasMatch() && !name.endsWith(QLatin1Char(' '));
}

qint64 msOf(const QString &iso)
{
    return std::max<qint64>(0, nanoseconds(iso) / 1000000);
}

// What Go's unicode.IsSpace takes for a space: restic trims these off a line.
bool isGoSpace(QChar c)
{
    return c.isSpace() || c == QChar(0x85);
}

} // namespace

bool isOwner(const QString &identifier)
{
    return matches(identifier, "[0-9a-f]{16}");
}

QString machineMark(const QByteArray &machineId)
{
    const QByteArray id = machineId.trimmed();
    if (!matches(QString::fromLatin1(id), "[0-9a-f]{32}") || id.count('0') == id.size())
        return {};
    // As sd_id128_get_machine_app_specific(): keyed with the identifier, over a name of our own.
    return QString::fromLatin1(QMessageAuthenticationCode::hash("org.grassfield.backup.owner", QByteArray::fromHex(id), QCryptographicHash::Sha256).toHex().left(32));
}

qint64 nanoseconds(const QString &iso)
{
    // Seconds from Qt, the fraction from the text: a millisecond is not enough to tell a file from its next version.
    const qsizetype dot = iso.indexOf(QLatin1Char('.'));
    qsizetype end = dot + 1;
    while (dot >= 0 && end < iso.size() && iso.at(end).isDigit())
        ++end;
    const QString whole = dot < 0 ? iso : iso.left(dot) + iso.mid(end);
    const QDateTime time = QDateTime::fromString(whole, Qt::ISODate);
    if (!time.isValid())
        return 0;
    return time.toSecsSinceEpoch() * 1000000000LL + (dot < 0 ? 0 : (iso.mid(dot + 1, end - dot - 1) + QStringLiteral("000000000")).left(9).toLongLong());
}

QString makeKey(const QByteArray &random)
{
    if (random.size() < kKeyLength)
        return {};
    QString raw;
    for (int i = 0; i < kKeyLength; ++i)
        raw += kAlphabet.at(uchar(random.at(i)) % 32); // 256 is a multiple of 32: no bias
    return grouped(raw);
}

QString normalizeKey(const QString &typed)
{
    QString raw;
    for (const QChar c : typed.toUpper()) {
        if (c.isSpace() || c == QLatin1Char('-') || c == QChar(0x2010) || c == QChar(0x2011) || c == QChar(0x2013))
            continue;
        const QChar read = c == QLatin1Char('O') ? QLatin1Char('0') : c == QLatin1Char('I') || c == QLatin1Char('L') ? QLatin1Char('1') : c;
        if (!kAlphabet.contains(read) || raw.size() >= kKeyLength)
            return {};
        raw += read;
    }
    return raw.size() == kKeyLength ? grouped(raw) : QString();
}

bool isOwnKey(const QString &key)
{
    return !key.isEmpty() && normalizeKey(key) == key;
}

QStringList keysInSheet(const QString &sheet)
{
    static const QRegularExpression key(QStringLiteral("(?<![0-9A-Z-])[0-9A-HJKMNP-TV-Z]{5}(?:-[0-9A-HJKMNP-TV-Z]{5}){5}(?![0-9A-Z-])"));
    QStringList out;
    const auto add = [&out](const QString &one) {
        if (!one.isEmpty() && !out.contains(one))
            out << one;
    };
    // A sheet of ours has its name first, in every language, then its keys between two lines of dashes, each on a line of its own that four
    // spaces set in (Engine::sheetText).
    static const QRegularExpression rule(QStringLiteral("^-{72}\\s*$"), QRegularExpression::MultilineOption);
    const QStringList parts = sheet.split(rule);
    const QStringList lines = parts.size() > 2 && parts.first().startsWith(QLatin1String("Grassfield")) ? parts.at(1).split(QLatin1Char('\n')) : QStringList();
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("    ")))
            add(line.trimmed());
    }
    for (auto it = key.globalMatch(sheet); it.hasNext();)
        add(it.next().captured());
    return out;
}

QStringList placesInSheet(const QString &sheet)
{
    QStringList out;
    if (!sheet.startsWith(QLatin1String("Grassfield")))
        return out;
    // Those under a key, up to the empty line that ends them: what opens a place itself is said in such a list too.
    const QStringList lines = sheet.split(QLatin1Char('\n'));
    bool key = false, listed = false;
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("    "))) {
            key = true;
        } else if (key && line.startsWith(kSheetPlace)) {
            listed = true;
            if (line.contains(kSheetWhere))
                out << line.trimmed();
        } else if (listed && line.trimmed().isEmpty()) {
            key = listed = false;
        }
    }
    return out;
}

QString Destination::location(const QString &where) const
{
    if (local())
        return QStringLiteral("local:") + (where.isEmpty() ? path : where);
    if (kind == QLatin1String("s3"))
        return QStringLiteral("s3:%1/%2/%3").arg(endpoint, bucket, folder);
    if (kind == QLatin1String("smb"))
        return QStringLiteral("rclone:") + QLatin1String(kRemote) + QLatin1Char(':') + share + QLatin1Char('/') + folder;
    if (kind == QLatin1String("webdav"))
        return QStringLiteral("rclone:") + QLatin1String(kRemote) + QLatin1Char(':') + folder;
    if (kind == QLatin1String("rclone"))
        return QStringLiteral("rclone:") + remote + QLatin1Char(':') + folder;
    // One slash after the host: from the account's home folder there; two: from the root.
    return QStringLiteral("sftp://%1@%2%3/%4").arg(user, bracketed(host), port > 0 ? QStringLiteral(":%1").arg(port) : QString(), folder);
}

QString Destination::address() const
{
    if (local())
        return path;
    if (kind == QLatin1String("s3"))
        return QStringLiteral("%1/%2/%3").arg(QUrl(endpoint).host(), bucket, folder);
    if (kind == QLatin1String("smb"))
        return QStringLiteral("smb://%1%2/%3/%4").arg(bracketed(host), port > 0 ? QStringLiteral(":%1").arg(port) : QString(), share, folder);
    if (kind == QLatin1String("webdav"))
        return endpoint + QLatin1Char('/') + folder;
    if (kind == QLatin1String("rclone"))
        return remote + QLatin1Char(':') + folder;
    // A port has no place in that form; the other one has it.
    return port > 0 ? location() : QStringLiteral("%1@%2:%3").arg(user, host, folder);
}

QJsonObject toJson(const Destination &d)
{
    QJsonObject o{{QStringLiteral("id"), d.id}, {QStringLiteral("kind"), d.kind}, {QStringLiteral("name"), d.name},
                  {QStringLiteral("repository"), d.repository}, {QStringLiteral("sheet"), d.sheet}};
    const auto put = [&o](const char *key, const QString &value) {
        if (!value.isEmpty())
            o.insert(QLatin1String(key), value);
    };
    put("path", d.path);
    put("device", d.device);
    put("inside", d.inside);
    put("endpoint", d.endpoint);
    put("bucket", d.bucket);
    put("region", d.region);
    put("host", d.host);
    put("share", d.share);
    put("domain", d.domain);
    put("remote", d.remote);
    put("user", d.user);
    put("folder", d.folder);
    put("lastResult", d.lastResult);
    const auto count = [&o](const char *key, qint64 value) {
        if (value > 0)
            o.insert(QLatin1String(key), double(value));
    };
    count("port", d.port);
    count("lastSuccess", d.lastSuccess);
    count("lastAttempt", d.lastAttempt);
    count("lastPrune", d.lastPrune);
    count("lastCheck", d.lastCheck);
    count("bytes", d.bytes);
    count("backups", d.backups);
    count("others", d.others);
    count("unread", d.unread);
    if (!d.unreadNames.isEmpty())
        o.insert(QStringLiteral("unreadNames"), QJsonArray::fromStringList(d.unreadNames));
    count("damaged", d.damaged);
    count("trouble", d.trouble);
    count("warned", d.warned);
    count("unlocked", d.unlocked);
    if (d.barred)
        o.insert(QStringLiteral("barred"), true);
    if (d.sheetOlder)
        o.insert(QStringLiteral("sheetOlder"), true);
    if (!d.undated.isEmpty()) {
        o.insert(QStringLiteral("undated"), QJsonArray::fromStringList(d.undated));
        count("undatedSince", d.undatedSince);
    }
    if (d.gaveUp)
        o.insert(QStringLiteral("gaveUp"), true);
    return o;
}

QString shownName(const QString &path)
{
    constexpr qsizetype most = 512;
    QString out = path;
    if (path.size() > most) {
        QString first = path.left(most / 2), last = path.right(most / 2);
        if (first.back().isHighSurrogate())
            first.chop(1);
        if (last.front().isLowSurrogate())
            last.remove(0, 1);
        out = first + QChar(0x2026) + last;
    }
    for (QChar &c : out) {
        if (c.category() == QChar::Other_Control)
            c = QChar(0xfffd);
    }
    return out;
}

Destination destinationFrom(const QJsonObject &o)
{
    Destination d;
    d.kind = text(o, "kind");
    d.name = text(o, "name", 256);
    d.path = text(o, "path");
    d.device = text(o, "device");
    d.inside = text(o, "inside");
    d.endpoint = text(o, "endpoint");
    d.bucket = text(o, "bucket");
    d.region = text(o, "region");
    d.host = text(o, "host");
    d.share = text(o, "share");
    d.domain = text(o, "domain");
    d.remote = text(o, "remote");
    d.user = text(o, "user");
    d.folder = text(o, "folder");
    d.port = int(number(o, "port"));
    d.repository = text(o, "repository");
    d.sheet = o.value(QLatin1String("sheet")).toBool();
    d.sheetOlder = o.value(QLatin1String("sheetOlder")).toBool();
    d.lastSuccess = number(o, "lastSuccess");
    d.lastAttempt = number(o, "lastAttempt");
    d.lastPrune = number(o, "lastPrune");
    d.lastCheck = number(o, "lastCheck");
    d.lastResult = text(o, "lastResult", 32);
    d.bytes = number(o, "bytes");
    d.backups = int(number(o, "backups"));
    d.others = int(number(o, "others"));
    d.unread = int(number(o, "unread"));
    const QJsonArray names = o.value(QLatin1String("unreadNames")).toArray();
    for (const QJsonValue &v : names)
        d.unreadNames << v.toString();
    d.damaged = int(number(o, "damaged"));
    d.trouble = number(o, "trouble");
    d.warned = number(o, "warned");
    d.unlocked = number(o, "unlocked");
    d.barred = o.value(QLatin1String("barred")).toBool();
    const QJsonArray undated = o.value(QLatin1String("undated")).toArray();
    for (const QJsonValue &v : undated) {
        if (isSnapshotId(v.toString())) // the same form
            d.undated << v.toString();
    }
    d.undatedSince = number(o, "undatedSince");
    d.gaveUp = o.value(QLatin1String("gaveUp")).toBool();
    const bool valid = (d.local() && d.path.startsWith(QLatin1Char('/')) && !d.device.isEmpty())
        || ((d.kind == QLatin1String("s3") || d.kind == QLatin1String("sftp") || d.throughRclone()) && checkServer(d).isEmpty());
    const QString id = text(o, "id");
    if (valid && matches(id, "[0-9a-f]{8}") && matches(d.repository, "[0-9a-f]{64}"))
        d.id = id;
    return d;
}

QString checkServer(Destination &d)
{
    const auto clean = [](QString folder, bool root) {
        folder = folder.trimmed();
        const bool fromRoot = root && folder.startsWith(QLatin1Char('/'));
        QStringList parts = folder.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            if (part == QLatin1String("..") || part == QLatin1String(".") || !matches(part, "[A-Za-z0-9._@+=, -]{1,128}"))
                return QString();
        }
        return parts.isEmpty() ? QString() : (fromRoot ? QStringLiteral("/") : QString()) + parts.join(QLatin1Char('/'));
    };
    if (d.folder.trimmed().isEmpty())
        d.folder = QStringLiteral("grassfield-backups");
    if (d.kind == QLatin1String("s3")) {
        QString address = d.endpoint.trimmed();
        if (!address.contains(QLatin1String("://")))
            address.prepend(QLatin1String("https://"));
        const QUrl url(address, QUrl::StrictMode);
        if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))
            || !matches(url.host(), "[A-Za-z0-9]([A-Za-z0-9.-]{0,251}[A-Za-z0-9])?") || !url.userInfo().isEmpty() || url.hasQuery()
            || url.hasFragment() || (!url.path().isEmpty() && url.path() != QLatin1String("/")))
            return QStringLiteral("address");
        d.endpoint = url.scheme() + QLatin1String("://") + url.host() + (url.port() > 0 ? QStringLiteral(":%1").arg(url.port()) : QString());
        d.bucket = d.bucket.trimmed();
        if (!matches(d.bucket, "[a-z0-9][a-z0-9.-]{1,61}[a-z0-9]"))
            return QStringLiteral("bucket");
        d.region = d.region.trimmed();
        if (!d.region.isEmpty() && !matches(d.region, "[A-Za-z0-9-]{1,64}"))
            return QStringLiteral("address");
        d.folder = clean(d.folder, false);
        return d.folder.isEmpty() ? QStringLiteral("folder") : QString();
    }
    if (d.kind == QLatin1String("webdav")) {
        QString address = d.endpoint.trimmed();
        if (!address.contains(QLatin1String("://")))
            address.prepend(QLatin1String("https://"));
        QUrl url(address, QUrl::StrictMode);
        const QString scheme = url.scheme();
        if (scheme == QLatin1String("davs") || scheme == QLatin1String("webdavs"))
            url.setScheme(QStringLiteral("https"));
        else if (scheme == QLatin1String("dav") || scheme == QLatin1String("webdav"))
            url.setScheme(QStringLiteral("http"));
        if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http")) || !isHost(url.host()) || !url.userInfo().isEmpty()
            || url.hasQuery() || url.hasFragment())
            return QStringLiteral("address");
        d.endpoint = url.adjusted(QUrl::StripTrailingSlash | QUrl::NormalizePathSegments).toString(QUrl::FullyEncoded);
        while (d.endpoint.endsWith(QLatin1Char('/')))
            d.endpoint.chop(1);
        d.user = d.user.trimmed();
        if (!isAccount(d.user) || d.user.contains(QLatin1Char(':'))) // the separator of the name and the password
            return QStringLiteral("user");
        d.folder = clean(d.folder, false);
        return d.folder.isEmpty() ? QStringLiteral("folder") : QString();
    }
    if (d.kind == QLatin1String("rclone")) {
        if (!isRemoteName(d.remote))
            return QStringLiteral("cloud");
        d.folder = clean(d.folder, false);
        return d.folder.isEmpty() ? QStringLiteral("folder") : QString();
    }
    d.host = d.host.trimmed();
    d.user = d.user.trimmed();
    if (d.kind == QLatin1String("smb")) {
        // As people have it: smb://server/share, \\server\share, //server/share or server/share, with folders after the share.
        QString address = d.host;
        address.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (address.startsWith(QLatin1String("smb:"), Qt::CaseInsensitive) || address.startsWith(QLatin1String("cifs:"), Qt::CaseInsensitive))
            address = address.mid(address.indexOf(QLatin1Char(':')) + 1);
        QStringList parts = address.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString host = parts.isEmpty() ? QString() : parts.takeFirst();
        static const QRegularExpression withPort(QRegularExpression::anchoredPattern(QStringLiteral("(\\[[^\\]]*\\]|[^:]*)(?::([0-9]{1,5}))?")));
        if (const auto m = withPort.match(host); m.hasMatch()) {
            host = m.captured(1);
            if (!m.captured(2).isEmpty())
                d.port = m.captured(2).toInt();
        }
        if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']')))
            host = host.mid(1, host.size() - 2);
        if (!isHost(host))
            return QStringLiteral("address");
        d.host = host;
        if (d.port < 0 || d.port > 65535)
            return QStringLiteral("port");
        if (!parts.isEmpty())
            d.share = parts.takeFirst();
        static const QRegularExpression share(QRegularExpression::anchoredPattern(QStringLiteral("[\\p{L}\\p{N}_][\\p{L}\\p{N}_.@+=,&()$' -]{0,79}")));
        if (!share.match(d.share).hasMatch() || d.share.endsWith(QLatin1Char(' ')))
            return QStringLiteral("share");
        if (!parts.isEmpty()) // the folder of the backups is in the one the address names
            d.folder = parts.join(QLatin1Char('/')) + QLatin1Char('/') + d.folder;
        if (const qsizetype at = d.user.indexOf(QLatin1Char('\\')); at > 0) {
            d.domain = d.user.left(at);
            d.user = d.user.mid(at + 1);
        }
        if (!isAccount(d.user) || d.user.contains(QLatin1Char('\\')) || (!d.domain.isEmpty() && !matches(d.domain, "[A-Za-z0-9][A-Za-z0-9.-]{0,254}")))
            return QStringLiteral("user");
        d.folder = clean(d.folder, false);
        return d.folder.isEmpty() ? QStringLiteral("folder") : QString();
    }
    if (!isHost(d.host))
        return QStringLiteral("address");
    if (!matches(d.user, "[A-Za-z0-9_][A-Za-z0-9._-]{0,63}"))
        return QStringLiteral("user");
    if (d.port < 0 || d.port > 65535)
        return QStringLiteral("port");
    d.folder = clean(d.folder, true);
    return d.folder.isEmpty() ? QStringLiteral("folder") : QString();
}

bool isPlain(const Destination &d)
{
    return (d.kind == QLatin1String("s3") || d.kind == QLatin1String("webdav")) && d.endpoint.startsWith(QLatin1String("http://"));
}

QList<QPair<QString, QString>> remoteSettings(const Destination &d, const QString &obscured)
{
    QList<QPair<QString, QString>> out;
    const auto put = [&out](const char *key, const QString &value) {
        if (!value.isEmpty())
            out << qMakePair(QStringLiteral("RCLONE_CONFIG_%1_%2").arg(QString::fromLatin1(kRemote).toUpper(), QLatin1String(key)), value);
    };
    if (d.kind == QLatin1String("smb")) {
        put("TYPE", QStringLiteral("smb"));
        put("HOST", d.host);
        put("PORT", d.port > 0 ? QString::number(d.port) : QString());
        put("DOMAIN", d.domain);
    } else if (d.kind == QLatin1String("webdav")) {
        put("TYPE", QStringLiteral("webdav"));
        put("URL", d.endpoint);
        put("VENDOR", QStringLiteral("other")); // a repository needs neither dates nor sums, and its files are small
    } else {
        return out;
    }
    put("USER", d.user);
    put("PASS", obscured);
    return out;
}

QList<Cloud> parseClouds(const QByteArray &json)
{
    QList<Cloud> out;
    const QJsonArray list = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        const Cloud c{text(o, "name", 128), text(o, "type", 64)};
        if (isRemoteName(c.name) && matches(c.type, "[a-z0-9_ -]{1,64}"))
            out << c;
    }
    return out;
}

bool isSnapshotId(const QString &id)
{
    return matches(id, "[0-9a-f]{64}");
}

QString escapePattern(const QString &path)
{
    QString out;
    out.reserve(path.size() + 8);
    for (const QChar c : path) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('*') || c == QLatin1Char('?') || c == QLatin1Char('['))
            out += QLatin1Char('\\');
        out += c;
    }
    return out;
}

QByteArray patternLine(const QString &pattern)
{
    QString out;
    out.reserve(pattern.size() + 8);
    for (qsizetype i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        const bool edge = i == 0 || i == pattern.size() - 1;
        if (c == QLatin1Char('\n') || c == QLatin1Char('\r') || c == QChar(0xfffd) || (edge && isGoSpace(c)))
            out += QLatin1Char('?');
        else if (c == QLatin1Char('$'))
            out += QLatin1String("$$");
        else
            out += c;
    }
    return out.toUtf8();
}

QByteArray patternFile(const QStringList &items, qsizetype most)
{
    QStringList kept = items; // many patterns are slow: restic tries each one on each file
    while (kept.size() > most) {
        // The deepest ones become their folders, until there are few enough or only the top is left.
        qsizetype deepest = 0;
        for (const QString &item : std::as_const(kept))
            deepest = std::max(deepest, item.count(QLatin1Char('/')));
        if (deepest == 0)
            break;
        QStringList next;
        QSet<QString> folders;
        for (const QString &item : std::as_const(kept)) {
            const bool deep = item.count(QLatin1Char('/')) == deepest;
            const QString one = deep ? item.left(item.lastIndexOf(QLatin1Char('/'))) : item;
            if (!folders.contains(one)) {
                folders.insert(one);
                next << one;
            }
        }
        kept = next;
    }
    QByteArray out;
    for (const QString &item : std::as_const(kept))
        out += patternLine(QLatin1Char('/') + escapePattern(item)) + '\n';
    return out;
}

QStringList retention()
{
    // Everything of the last day first: two backups of one hour (Back Up Now) are both kept until then.
    return {QStringLiteral("--keep-within"), QStringLiteral("24h"), QStringLiteral("--keep-hourly"), QStringLiteral("24"), QStringLiteral("--keep-daily"), QStringLiteral("7"),
            QStringLiteral("--keep-weekly"), QStringLiteral("5"), QStringLiteral("--keep-monthly"), QStringLiteral("12")};
}

QString reasonFor(int exitCode, const QString &errors)
{
    const auto says = [&errors](std::initializer_list<const char *> words) {
        return std::any_of(words.begin(), words.end(), [&errors](const char *w) { return errors.contains(QLatin1String(w), Qt::CaseInsensitive); });
    };
    if (exitCode == 10)
        return QStringLiteral("missing");
    // A damaged lock holds the place as another program's does.
    if (exitCode == 11 || says({"invalid lock file", "unable to create lock in backend: ciphertext verification failed"}))
        return QStringLiteral("busy");
    if (exitCode == 12)
        return QStringLiteral("key");
    if (exitCode == 130)
        return QStringLiteral("stopped");
    if (says({"unable to decrypt configuration", "failed to load config file"}))
        return QStringLiteral("locked");
    if (says({"didn't find section in config file"}))
        return QStringLiteral("cloud");
    if (says({"x509:", "tls: failed to verify certificate"}))
        return QStringLiteral("certificate");
    if (says({"no space left on device", "disk quota exceeded", "because the disk was full", "insufficient storage", "storagequotaexceeded", "quotalimitreached"}))
        return QStringLiteral("full");
    if (says({"host key verification failed", "remote host identification has changed"}))
        return QStringLiteral("hostkey");
    if (says({"access denied", "accessdenied", "invalidaccesskeyid", "signaturedoesnotmatch", "permission denied (", "access key id you provided",
              "signature we calculated", "attempted logon is invalid", "account is currently disabled", "account has been automatically locked", "account password has expired",
              "401 unauthorized", "403 forbidden", "couldn't fetch token", "invalid_grant"}))
        return QStringLiteral("login");
    if (says({"specified share name cannot be found"}))
        return QStringLiteral("share");
    if (says({"read-only file system", "permission denied"}))
        return QStringLiteral("readonly");
    if (says({"connection refused", "no such host", "could not resolve", "timed out", "timeout", "network is unreachable", "no route to host",
              "connection reset", "connection closed", "server misbehaving", "unable to start the sftp session"}))
        return QStringLiteral("offline");
    return QStringLiteral("failed");
}

bool isRefusal(const QString &reason)
{
    static const QStringList all{QStringLiteral("full"), QStringLiteral("login"), QStringLiteral("share"), QStringLiteral("readonly"), QStringLiteral("certificate"),
                                 QStringLiteral("hostkey"), QStringLiteral("cloud"), QStringLiteral("locked")};
    return all.contains(reason);
}

QStringList excludesFor(const QString &home, const QStringList &destinationFolders, const QStringList &chosen)
{
    QStringList out{escapePattern(home) + QStringLiteral("/.cache"), escapePattern(home) + QStringLiteral("/.local/share/Trash"),
                    escapePattern(home) + QStringLiteral("/.var/app/*/cache"), QLatin1String(kStagingPrefix) + QStringLiteral("*")};
    for (const QString &folder : destinationFolders + chosen) {
        // Only what is in the home, and never the home itself.
        if (folder != home && isWithin(folder, home) && !out.contains(escapePattern(folder)))
            out << escapePattern(folder);
    }
    return out;
}

namespace {

// Another program may save several folders at once: the one that holds them all.
QString commonFolder(const QJsonArray &paths)
{
    QString out;
    for (const QJsonValue &v : paths) {
        const QString path = v.toString();
        if (!path.startsWith(QLatin1Char('/')))
            return {};
        if (out.isEmpty())
            out = path;
        while (!isWithin(path, out))
            out.truncate(std::max<qsizetype>(1, out.lastIndexOf(QLatin1Char('/'))));
    }
    return out;
}

} // namespace

QList<Snapshot> parseSnapshots(const QByteArray &json)
{
    QList<Snapshot> out;
    const QJsonArray list = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        const QJsonArray paths = o.value(QLatin1String("paths")).toArray();
        Snapshot s;
        s.id = o.value(QLatin1String("id")).toString();
        s.original = o.value(QLatin1String("original")).toString();
        const QJsonArray tags = o.value(QLatin1String("tags")).toArray();
        for (const QJsonValue &tag : tags) {
            const QString whose = tag.toString().mid(qsizetype(std::strlen(kOwnerTag)));
            if (tag.toString().startsWith(QLatin1String(kOwnerTag)) && isOwner(whose))
                s.owner = whose;
        }
        s.host = o.value(QLatin1String("hostname")).toString();
        s.root = commonFolder(paths);
        s.time = msOf(o.value(QLatin1String("time")).toString());
        const QJsonObject summary = o.value(QLatin1String("summary")).toObject();
        s.files = number(summary, "total_files_processed");
        s.bytes = number(summary, "total_bytes_processed");
        s.added = number(summary, "data_added_packed");
        if (isSnapshotId(s.id) && s.root.startsWith(QLatin1Char('/')) && s.time > 0)
            out << s;
    }
    std::sort(out.begin(), out.end(), [](const Snapshot &a, const Snapshot &b) { return a.time < b.time; });
    return out;
}

int madeByOthers(const QList<Snapshot> &snapshots, const QString &owner)
{
    return int(std::count_if(snapshots.begin(), snapshots.end(), [&owner](const Snapshot &s) { return s.owner != owner; }));
}

QStringList forgottenDates(const QByteArray &json)
{
    QStringList out;
    const QJsonArray groups = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &group : groups) {
        const QJsonArray gone = group.toObject().value(QLatin1String("remove")).toArray();
        for (const QJsonValue &one : gone)
            out << one.toObject().value(QLatin1String("time")).toString();
    }
    return out;
}

QStringList oldest(const QList<Snapshot> &snapshots, const QString &owner)
{
    QStringList out;
    for (const Snapshot &s : snapshots) {
        if (s.owner == owner)
            out << s.id;
    }
    if (out.size() < 2)
        return {};
    return out.mid(0, std::clamp<qsizetype>(out.size() / 4, 1, 1000)); // an argument each: a thousand at a time
}

qint64 prunedBytes(const QByteArray &out)
{
    for (const QByteArray &line : out.split('\n')) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QJsonObject bytes = o.value(QLatin1String("bytes")).toObject();
        if (o.value(QLatin1String("message_type")) == QLatin1String("summary") && bytes.contains(QLatin1String("remove_total"))) // "unreferenced", what a failed backup left, is in it
            return qint64(bytes.value(QLatin1String("remove_total")).toDouble());
    }
    return -1;
}

void Addition::tried(const QByteArray &line, const std::function<File(const QString &)> &find)
{
    if (line.contains("\"action\":\"unchanged\"")) // nearly all of them
        return;
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    const QString type = o.value(QLatin1String("message_type")).toString();
    if (type == QLatin1String("summary")) {
        m_added = qint64(o.value(QLatin1String("data_added_packed")).toDouble(-1));
        return;
    }
    const QString action = o.value(QLatin1String("action")).toString(), item = o.value(QLatin1String("item")).toString();
    if (type != QLatin1String("verbose_status") || (action != QLatin1String("new") && action != QLatin1String("modified")) || item.endsWith(QLatin1Char('/')))
        return;
    const File file = find(item);
    if (file.size <= 0)
        return;
    const qint64 sent = qint64(o.value(QLatin1String("data_size")).toDouble());
    const Key key(file.size, file.time);
    Same &same = m_files[key];
    same.held = std::max(same.held, std::min(file.held, file.size));
    same.sent += sent;
    // One that sends nothing is not one that changed: it is as an older backup has it, whatever the newest one has of that name.
    if (sent > 0 && sent < same.held)
        m_changed.insert(item, key);
}

void Addition::listed(const QByteArray &line)
{
    if (!line.contains("\"type\":\"file\""))
        return;
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    const Key key(qint64(o.value(QLatin1String("size")).toDouble()), nanoseconds(o.value(QLatin1String("mtime")).toString()));
    if (const auto same = m_files.find(key); same != m_files.end())
        same->there = true;
    if (const auto changed = m_changed.constFind(o.value(QLatin1String("path")).toString()); changed != m_changed.constEnd())
        m_files[*changed].there = true;
}

qint64 Addition::bytes() const
{
    if (m_added < 0)
        return -1;
    qint64 out = m_added;
    for (const Same &file : m_files)
        out += file.there ? 0 : std::max<qint64>(0, file.held - file.sent);
    return out;
}

bool fits(qint64 needed, qint64 room)
{
    return needed >= 0 && room >= 0 && needed + needed / 50 + 1024 * 1024 <= room;
}

QStringList toCopy(const QList<Snapshot> &source, const QList<Snapshot> &destination, const QString &owner, const QString &made, qint64 now)
{
    qint64 newest = 0;
    for (const Snapshot &s : destination) {
        if (s.owner == owner && s.time <= now)
            newest = std::max(newest, s.time);
    }
    QStringList out;
    for (const Snapshot &s : source) {
        if (s.owner == owner && (s.id == made || (s.time > newest && s.time <= now)) && !hasBackup(destination, source, s.id))
            out << s.id;
    }
    return out;
}

bool hasBackup(const QList<Snapshot> &destination, const QList<Snapshot> &source, const QString &id)
{
    // A copy of a copy names the first one.
    const auto itself = std::find_if(source.begin(), source.end(), [&id](const Snapshot &s) { return s.id == id; });
    const QString first = itself == source.end() || itself->original.isEmpty() ? id : itself->original;
    return !id.isEmpty() && std::any_of(destination.begin(), destination.end(), [&](const Snapshot &s) { return s.id == first || s.original == first || s.id == id || s.original == id; });
}

qint64 lockTime(const QByteArray &json)
{
    return msOf(QJsonDocument::fromJson(json).object().value(QLatin1String("time")).toString());
}

bool isExclusiveLock(const QByteArray &json)
{
    const QJsonObject lock = QJsonDocument::fromJson(json).object();
    return lock.isEmpty() || lock.value(QLatin1String("exclusive")).toBool();
}

bool isDamagedLock(const QByteArray &errors)
{
    return errors.contains(">): invalid data returned") || errors.contains("invalid data in lock file") || errors.contains("ciphertext verification failed");
}

qint64 lockAge(const QList<qint64> &times, qint64 now)
{
    qint64 out = 0;
    for (const qint64 time : times) {
        if (time <= now + 60 * 60 * 1000)
            out = std::max(out, time);
    }
    return out;
}

bool lockHadTime(qint64 then, qint64 uptime, qint64 wait)
{
    return then <= 0 || (uptime >= then ? uptime - then : uptime) >= wait;
}

QList<Found> parseFind(const QByteArray &json, const QString &path, const QString &destination, const QList<Snapshot> &snapshots)
{
    QHash<QString, Snapshot> known;
    for (const Snapshot &s : snapshots)
        known.insert(s.id, s);
    QList<Found> out;
    const QJsonArray list = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        const QString id = o.value(QLatin1String("snapshot")).toString();
        if (!known.contains(id))
            continue;
        const QJsonArray matchesHere = o.value(QLatin1String("matches")).toArray();
        for (const QJsonValue &m : matchesHere) {
            const QJsonObject f = m.toObject();
            if (f.value(QLatin1String("path")).toString() != path)
                continue; // the pattern also matches at the end of a longer path
            const QString type = f.value(QLatin1String("type")).toString();
            if (type != QLatin1String("file") && type != QLatin1String("dir") && type != QLatin1String("symlink"))
                continue;
            out << Found{destination, id, known.value(id).time, type, number(f, "size"), f.value(QLatin1String("mtime")).toString(), path, known.value(id).owner, known.value(id).host};
        }
    }
    return out;
}

QJsonArray mergeVersions(const QList<Found> &found, const QString &owner)
{
    struct Version {
        Found newest;
        QJsonArray places;
        QSet<QString> destinations;
        bool own;
    };
    QList<Version> versions;
    QHash<QString, int> byKey;
    QList<Found> sorted = found;
    std::stable_sort(sorted.begin(), sorted.end(), [](const Found &a, const Found &b) { return a.taken > b.taken; });
    for (const Found &f : sorted) {
        const QString key = f.type == QLatin1String("dir") ? QStringLiteral("dir/%1").arg(f.taken) : QStringLiteral("%1/%2/%3").arg(f.type, f.mtime).arg(f.size);
        if (!byKey.contains(key)) {
            byKey.insert(key, int(versions.size()));
            versions << Version{f, {}, {}, false};
        }
        Version &v = versions[byKey.value(key)];
        v.own = v.own || (!owner.isEmpty() && f.owner == owner);
        if (v.destinations.contains(f.destination))
            continue; // the newest backup of a destination that has it is enough
        v.destinations.insert(f.destination);
        v.places << QJsonObject{{QStringLiteral("destination"), f.destination}, {QStringLiteral("snapshot"), f.snapshot}, {QStringLiteral("path"), f.path}};
    }
    QJsonArray out;
    for (const Version &v : std::as_const(versions)) {
        out << QJsonObject{{QStringLiteral("taken"), double(v.newest.taken)}, {QStringLiteral("modified"), double(msOf(v.newest.mtime))},
                           {QStringLiteral("type"), v.newest.type}, {QStringLiteral("size"), double(v.newest.size)}, {QStringLiteral("from"), v.own ? QString() : v.newest.host},
                           {QStringLiteral("places"), v.places}};
    }
    return out;
}

QString besideName(const QString &name, const QDateTime &when, bool folder, int n)
{
    QString stem = name;
    QString suffix;
    if (!folder) {
        // ".tar.gz" stays whole; a hidden file's leading dot is no suffix.
        static const QRegularExpression doubled(QStringLiteral("(\\.tar\\.[A-Za-z0-9]{1,5})$"));
        const auto m = doubled.match(name);
        const qsizetype dot = m.hasMatch() ? m.capturedStart() : name.lastIndexOf(QLatin1Char('.'));
        if (dot > 0 && dot < name.size() - 1) {
            stem = name.left(dot);
            suffix = name.mid(dot);
        }
    }
    const QString mark = QStringLiteral(" (%1)%2").arg(when.toString(QStringLiteral("yyyy-MM-dd HH.mm")), n > 1 ? QStringLiteral(" %1").arg(n) : QString());
    // 255 bytes is the longest name; the stem gives way.
    while (!stem.isEmpty() && (stem + mark + suffix).toUtf8().size() > 255)
        stem.chop(stem.size() > 1 && stem.at(stem.size() - 1).isLowSurrogate() ? 2 : 1);
    return stem + mark + suffix;
}

QString cleanRelative(const QString &relative, bool *ok)
{
    *ok = false;
    if (relative.startsWith(QLatin1Char('/')) || relative.contains(QChar(0)))
        return {};
    const QStringList parts = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        if (part == QLatin1String("..") || part == QLatin1String("."))
            return {};
    }
    *ok = true;
    return parts.join(QLatin1Char('/'));
}

bool isPlainPath(const QString &path)
{
    if (!path.startsWith(QLatin1Char('/')) || path.contains(QChar(0)))
        return false;
    const QStringList parts = path.mid(1).split(QLatin1Char('/'));
    return std::none_of(parts.begin(), parts.end(), [](const QString &part) { return part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."); });
}

bool isWithin(const QString &path, const QString &root)
{
    return path == root || path.startsWith(root.endsWith(QLatin1Char('/')) ? root : root + QLatin1Char('/'));
}

QStringList mountsIn(const QByteArray &mountinfo, const QString &home, const std::function<bool(const QString &)> &isAnother)
{
    struct Mount {
        QByteArray device;
        QString point;
    };
    QList<Mount> inside;
    Mount own;
    for (const QByteArray &line : mountinfo.split('\n')) {
        const QList<QByteArray> fields = line.split(' ');
        if (fields.size() < 5)
            continue;
        // A space, a tab, a newline and a backslash are written as \040 and so on (proc_pid_mountinfo(5)).
        QByteArray point;
        const QByteArray &raw = fields.at(4);
        for (qsizetype i = 0; i < raw.size(); ++i) {
            bool octal = false;
            const int code = raw.at(i) == '\\' ? raw.mid(i + 1, 3).toInt(&octal, 8) : 0;
            point += octal ? char(code) : raw.at(i);
            i += octal ? 3 : 0;
        }
        const Mount mount{fields.at(2), QString::fromUtf8(point)};
        if (mount.point != home && isWithin(mount.point, home))
            inside << mount;
        else if (isWithin(home, mount.point) && mount.point.size() >= own.point.size())
            own = mount;
    }
    std::sort(inside.begin(), inside.end(), [](const Mount &a, const Mount &b) { return a.point < b.point; });
    QStringList out;
    for (const Mount &mount : std::as_const(inside)) {
        if (std::any_of(out.cbegin(), out.cend(), [&mount](const QString &known) { return isWithin(mount.point, known); }))
            continue;
        if (mount.device != own.device || isAnother(mount.point))
            out << mount.point;
    }
    return out;
}

} // namespace grassfield::backup
