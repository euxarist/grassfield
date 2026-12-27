#include "logic.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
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

QString keyInSheet(const QString &sheet)
{
    static const QRegularExpression key(QStringLiteral("(?<![0-9A-Z-])[0-9A-HJKMNP-TV-Z]{5}(?:-[0-9A-HJKMNP-TV-Z]{5}){5}(?![0-9A-Z-])"));
    return key.match(sheet).captured();
}

QString Destination::location(const QString &where) const
{
    if (local())
        return QStringLiteral("local:") + (where.isEmpty() ? path : where);
    if (kind == QLatin1String("s3"))
        return QStringLiteral("s3:%1/%2/%3").arg(endpoint, bucket, folder);
    // One slash after the host: from the account's home folder there; two: from the root.
    return QStringLiteral("sftp://%1@%2%3/%4").arg(user, host.contains(QLatin1Char(':')) ? QLatin1Char('[') + host + QLatin1Char(']') : host,
                                                   port > 0 ? QStringLiteral(":%1").arg(port) : QString(), folder);
}

QString Destination::address() const
{
    if (local())
        return path;
    if (kind == QLatin1String("s3"))
        return QStringLiteral("%1/%2/%3").arg(QUrl(endpoint).host(), bucket, folder);
    return QStringLiteral("%1@%2:%3").arg(user, host, folder);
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
    count("unread", d.unread);
    count("damaged", d.damaged);
    count("trouble", d.trouble);
    count("warned", d.warned);
    return o;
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
    d.user = text(o, "user");
    d.folder = text(o, "folder");
    d.port = int(number(o, "port"));
    d.repository = text(o, "repository");
    d.sheet = o.value(QLatin1String("sheet")).toBool();
    d.lastSuccess = number(o, "lastSuccess");
    d.lastAttempt = number(o, "lastAttempt");
    d.lastPrune = number(o, "lastPrune");
    d.lastCheck = number(o, "lastCheck");
    d.lastResult = text(o, "lastResult", 32);
    d.bytes = number(o, "bytes");
    d.backups = int(number(o, "backups"));
    d.unread = int(number(o, "unread"));
    d.damaged = int(number(o, "damaged"));
    d.trouble = number(o, "trouble");
    d.warned = number(o, "warned");
    const bool valid = (d.local() && d.path.startsWith(QLatin1Char('/')) && !d.device.isEmpty())
        || ((d.kind == QLatin1String("s3") || d.kind == QLatin1String("sftp")) && checkServer(d).isEmpty());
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
    d.host = d.host.trimmed();
    d.user = d.user.trimmed();
    // Never something ssh could read as an option.
    if (!matches(d.host, "[A-Za-z0-9]([A-Za-z0-9.-]{0,251}[A-Za-z0-9])?") && !matches(d.host, "[0-9A-Fa-f:]{2,45}"))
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
    return d.kind == QLatin1String("s3") && d.endpoint.startsWith(QLatin1String("http://"));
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

QByteArray patternFile(const QStringList &items, int most)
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
    if (exitCode == 11)
        return QStringLiteral("busy");
    if (exitCode == 12)
        return QStringLiteral("key");
    if (exitCode == 130)
        return QStringLiteral("stopped");
    if (says({"no space left on device", "disk quota exceeded"}))
        return QStringLiteral("full");
    if (says({"host key verification failed", "remote host identification has changed"}))
        return QStringLiteral("hostkey");
    if (says({"access denied", "accessdenied", "invalidaccesskeyid", "signaturedoesnotmatch", "permission denied (", "access key id you provided",
              "signature we calculated"}))
        return QStringLiteral("login");
    if (says({"read-only file system", "permission denied"}))
        return QStringLiteral("readonly");
    if (says({"connection refused", "no such host", "could not resolve", "timed out", "timeout", "network is unreachable", "no route to host",
              "connection reset", "connection closed", "server misbehaving", "unable to start the sftp session"}))
        return QStringLiteral("offline");
    return QStringLiteral("failed");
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

QList<Snapshot> parseSnapshots(const QByteArray &json)
{
    QList<Snapshot> out;
    const QJsonArray list = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        if (!o.value(QLatin1String("tags")).toArray().contains(QLatin1String(kTag)))
            continue;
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
        s.root = paths.size() == 1 ? paths.first().toString() : QString();
        s.time = msOf(o.value(QLatin1String("time")).toString());
        const QJsonObject summary = o.value(QLatin1String("summary")).toObject();
        s.files = number(summary, "total_files_processed");
        s.bytes = number(summary, "total_bytes_processed");
        if (isSnapshotId(s.id) && s.root.startsWith(QLatin1Char('/')) && s.time > 0)
            out << s;
    }
    std::sort(out.begin(), out.end(), [](const Snapshot &a, const Snapshot &b) { return a.time < b.time; });
    return out;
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
        v.own = v.own || f.owner == owner;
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

} // namespace grassfield::backup
