#include "archivelogic.h"

#include "filelogic.h"

#include <QRegularExpression>
#include <QStringDecoder>

#include <algorithm>
#include <initializer_list>

namespace ArchiveLogic
{
namespace
{
// Longest first: ".tar.gz" before ".gz" (a lone .gz is no archive of several items: left to the applications).
const QStringList kExtensions = {QStringLiteral(".tar.gz"), QStringLiteral(".tar.bz2"), QStringLiteral(".tar.xz"), QStringLiteral(".tar.zst"),
                                 QStringLiteral(".tgz"),    QStringLiteral(".tbz2"),    QStringLiteral(".txz"),    QStringLiteral(".tzst"),
                                 QStringLiteral(".tar"),    QStringLiteral(".zip"),     QStringLiteral(".7z"),
                                 QStringLiteral(".rar")};

// Archives by their format, something else by their use: a comic, a disc. A double-click leaves them to their applications; the item
// menu offers Expand.
const QStringList kOthers = {QStringLiteral(".cbz"), QStringLiteral(".cbr"), QStringLiteral(".cb7"), QStringLiteral(".iso")};

QString extensionOf(const QString &name, const QStringList &known = kExtensions + kOthers)
{
    for (const QString &ext : known) {
        if (name.size() > ext.size() && name.endsWith(ext, Qt::CaseInsensitive))
            return name.right(ext.size());
    }
    return {};
}
} // namespace

bool isArchive(const QString &name)
{
    return !extensionOf(name, kExtensions).isEmpty();
}

bool canExpand(const QString &name)
{
    return !extensionOf(name).isEmpty();
}

QString stripArchiveExtension(const QString &name)
{
    const QString ext = extensionOf(name);
    return ext.isEmpty() ? name : name.chopped(ext.size());
}

QString formatOf(const QString &id)
{
    static const QStringList known = {QStringLiteral("zip"), QStringLiteral("7z"), QStringLiteral("tar.zst"), QStringLiteral("tar.gz"), QStringLiteral("tar.xz")};
    return known.contains(id) ? id : known.first();
}

bool takesPassword(const QString &format)
{
    return formatOf(format) == QLatin1String("zip");
}

bool passwordFits(const QString &password)
{
    static const QRegularExpression control(QStringLiteral("[\\x00-\\x1f\\x7f]"));
    return !password.isEmpty() && password.toUtf8().size() <= 1023 && !password.contains(control);
}

QString compressName(const QStringList &names, const std::function<bool(const QString &)> &exists, const QString &format, const QString &stem)
{
    // The Finder's names; uniqueName counts " 2", " 3"… on the stem, the extension stays last.
    const QString extension = QLatin1Char('.') + formatOf(format);
    const QString base = !stem.isEmpty() ? stem : names.size() == 1 ? names.first() : QStringLiteral("Archive");
    return FileLogic::uniqueName(base, [&](const QString &candidate) { return exists(candidate + extension); }) + extension;
}

QString expandName(const QString &archiveName, const QStringList &topLevel, const std::function<bool(const QString &)> &exists)
{
    if (topLevel.size() == 1) {
        // One item keeps its name: " 2" goes before its extension for a file ("notes 2.txt"), at the end for a folder.
        const QString &name = topLevel.first();
        if (!exists(name))
            return name;
        const int stem = FileLogic::baseNameLength(name, false);
        const QString base = name.left(stem);
        const QString ext = name.mid(stem);
        return FileLogic::uniqueName(base, [&](const QString &candidate) { return exists(candidate + ext); }) + ext;
    }
    return FileLogic::uniqueName(stripArchiveExtension(archiveName), exists);
}

QStringList compressArgs(const QString &archivePath, const QString &folder, const QStringList &names, const QString &format, bool password)
{
    // A tar is a pax one: names in any script and files of any size.
    const QString kind = formatOf(format);
    QStringList args = {QStringLiteral("--format"), kind == QLatin1String("zip") ? kind : kind == QLatin1String("7z") ? QStringLiteral("7zip") : QStringLiteral("pax")};
    if (kind == QLatin1String("tar.zst"))
        args << QStringLiteral("--zstd");
    else if (kind == QLatin1String("tar.gz"))
        args << QStringLiteral("--gzip");
    else if (kind == QLatin1String("tar.xz"))
        args << QStringLiteral("--xz");
    if (password && takesPassword(kind))
        args << QStringLiteral("--options") << QStringLiteral("zip:encryption=aes256");
    args += QStringList{QStringLiteral("-s"), QStringLiteral(",^\\./,,S"), QStringLiteral("-cf"), archivePath, QStringLiteral("-C"), folder, QStringLiteral("--")};
    for (const QString &name : names)
        args.append(QStringLiteral("./") + name);
    return args;
}

bool isPart(const QString &name)
{
    static const QRegularExpression part(QStringLiteral(R"(\.(part\d+\.rar|r\d\d|7z\.\d{3}|zip\.\d{3}|z\d\d)$)"), QRegularExpression::CaseInsensitiveOption);
    return part.match(name).hasMatch();
}

void NameCheck::feed(const QByteArray &chunk)
{
    if (old)
        return;
    m_partial += chunk;
    qsizetype newline;
    while (!old && (newline = m_partial.indexOf('\n')) >= 0) {
        line(m_partial.left(newline));
        m_partial.remove(0, newline + 1);
    }
    if (m_partial.size() > 64 * 1024)
        m_partial.clear(); // no listing line
}

void NameCheck::line(const QByteArray &text)
{
    // bsdtar writes a byte it can't show as "\202" (all but ASCII, without a UTF-8 locale) and a "\" as "\\": the bytes themselves say
    // whether the name is UTF-8.
    QByteArray bytes;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const auto digit = [&text, i](qsizetype n) { return i + n < text.size() && text.at(i + n) >= '0' && text.at(i + n) <= '7'; };
        if (text.at(i) != '\\') {
            bytes += text.at(i);
        } else if (digit(1) && digit(2) && digit(3)) {
            bytes += char((text.at(i + 1) - '0') * 64 + (text.at(i + 2) - '0') * 8 + (text.at(i + 3) - '0'));
            i += 3;
        } else {
            ++i;
        }
    }
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString read = utf8(bytes);
    old = utf8.hasError();
}

QStringList expandArgs(const QString &archivePath, const QString &intoFolder, bool oldNames)
{
    if (oldNames) {
        QStringList args = expandArgs(archivePath, intoFolder);
        args << QStringLiteral("--options") << QStringLiteral("zip:hdrcharset=CP850");
        return args;
    }
    return {QStringLiteral("-xf"),           archivePath,
            QStringLiteral("-C"),            intoFolder,
            QStringLiteral("--no-same-owner"), QStringLiteral("--no-same-permissions"),
            QStringLiteral("--no-acls"),     QStringLiteral("--no-fflags"),
            QStringLiteral("--no-xattrs")};
}

QStringList listArgs(const QString &archivePath)
{
    return {QStringLiteral("-tvf"), archivePath};
}

std::optional<qint64> listedSize(const QString &listing)
{
    ListingTally tally;
    tally.feed(listing.toLocal8Bit());
    tally.finish();
    return tally.total();
}

void ListingTally::feed(const QByteArray &chunk)
{
    qsizetype from = 0;
    while (from < chunk.size()) {
        const qsizetype newline = chunk.indexOf('\n', from);
        const qsizetype end = newline < 0 ? chunk.size() : newline;
        if (!m_skipping) {
            if (m_partial.size() + (end - from) > kMaxLine) {
                // Too long to be a listing line: the size is unknown, and the rest of the line is skipped.
                m_known = false;
                m_skipping = true;
                m_partial.clear();
            } else {
                m_partial.append(chunk.constData() + from, end - from);
            }
        }
        if (newline < 0)
            return;
        if (!m_skipping)
            line(m_partial);
        else
            ++m_entries;
        m_partial.clear();
        m_skipping = false;
        from = newline + 1;
    }
}

void ListingTally::finish()
{
    if (m_skipping)
        ++m_entries;
    else if (!m_partial.isEmpty())
        line(m_partial);
    m_partial.clear();
    m_skipping = false;
}

void ListingTally::line(const QByteArray &text)
{
    // "-rw-r--r--  0 user   group     1234 Oct 26 12:00 name": permissions, links, owner, group, size, date… An owner or
    // group with a space would shift the columns: any line whose fifth column is no number makes the size unknown.
    const QList<QByteArray> columns = text.simplified().split(' ');
    if (text.trimmed().isEmpty())
        return;
    ++m_entries;
    if (!m_known)
        return;
    if (columns.size() < 6) {
        m_known = false;
        return;
    }
    bool ok = false;
    const qint64 size = columns.at(4).toLongLong(&ok);
    if (!ok || size < 0 || m_total + size < m_total) {
        m_known = false;
        return;
    }
    m_total += size;
}

bool asksPassword(const QByteArray &stderrText)
{
    // bsdtar's own words, in no other language (passphrase.c): a question, without the end of its line.
    return stderrText.endsWith(kPasswordQuestion);
}

Failure failureOf(const QString &stderrText)
{
    const QString t = stderrText.toLower();
    const auto says = [&t](std::initializer_list<const char *> words) {
        return std::any_of(words.begin(), words.end(), [&t](const char *word) { return t.contains(QLatin1String(word)); });
    };
    // The disk first: such a line also names an item, whose name may hold any of the words below.
    if (says({"no space left", "disk quota"}))
        return Failure::NoSpace;
    if (says({"permission denied", "read-only file system", "operation not permitted"}))
        return Failure::Refused;
    if (says({"encrypted", "encryption", "password"}))
        return Failure::Encrypted;
    if (says({"passphrase"}))
        return Failure::Password;
    if (says({"truncated", "unrecognized archive format", "damaged", "corrupt", "bad crc", "checksum", "decompression failed", "invalid central directory", "unexpected end", "invalid header", "malformed"}))
        return Failure::Damaged;
    return Failure::Other;
}

} // namespace ArchiveLogic
