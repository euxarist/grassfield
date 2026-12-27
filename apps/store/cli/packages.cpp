#include "packages.h"

#include "catalog.h"
#include "childprocess.h"
#include "pacman.h"

#include <QLocale>

#include <algorithm>

namespace grassfield::land {

namespace {

constexpr qint64 kMaxOut = 128 * 1024 * 1024; // the repositories' records are about 13 MB today

// What a repository wrote, on its way to a terminal: no control character stays.
QString plainText(const QString &text)
{
    const bool simple = text.size() <= 400 && std::all_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() >= 0x20 && c.unicode() < 0x7f; });
    return simple ? text : store::cleanPlainText(text, 400, false);
}

QStringList list(const QString &value)
{
    // pacman writes the members of a list two spaces apart (a licence may hold single spaces).
    if (value.isEmpty() || value == QLatin1String("None"))
        return {};
    QStringList members = value.split(QStringLiteral("  "), Qt::SkipEmptyParts);
    for (QString &m : members)
        m = plainText(m);
    return members;
}

QDateTime date(const QString &value)
{
    return QLocale::c().toDateTime(value.simplified(), QStringLiteral("ddd MMM d HH:mm:ss yyyy"));
}

// catalog.h's isPackageName and cleanPlainText without their cost: fifteen thousand records are read at every command.
bool isName(const QString &name)
{
    if (name.isEmpty() || name.size() > 128)
        return false;
    for (qsizetype i = 0; i < name.size(); ++i) {
        const ushort c = name.at(i).unicode();
        const bool letter = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '@' || c == '_' || c == '+';
        if (!letter && (i == 0 || (c != '.' && c != '-')))
            return false;
    }
    return true;
}

// Whether `version` follows `rule`, ">=1.2"; unread, the rule counts as followed (the careful answer for a conflict).
bool follows(const QString &version, const QString &rule)
{
    const QString sign = rule.left(rule.size() > 1 && rule.at(1) == QLatin1Char('=') ? 2 : 1);
    const store::ChildResult r = store::runChild(QStringLiteral("/usr/bin/vercmp"), {version, rule.mid(sign.size())});
    bool read = false;
    const int order = r.out.trimmed().toInt(&read);
    if (!r.ok() || !read)
        return true;
    return (order == 0 && sign.contains(QLatin1Char('='))) || (order < 0 && sign.startsWith(QLatin1Char('<'))) || (order > 0 && sign.startsWith(QLatin1Char('>')));
}

} // namespace

bool meets(const Package &p, const QString &wanted)
{
    const QString name = bareName(wanted), rule = wanted.mid(name.size());
    if (p.name == name && (rule.isEmpty() || follows(p.version, rule)))
        return true;
    return std::any_of(p.provides.cbegin(), p.provides.cend(), [&](const QString &given) {
        const QString version = given.section(QLatin1Char('='), 1);
        return bareName(given) == name && (rule.isEmpty() || (!version.isEmpty() && follows(version, rule)));
    });
}

bool inConflict(const Package &a, const Package &b)
{
    if (a.name == b.name)
        return false;
    const auto against = [](const Package &one, const Package &other) {
        return std::any_of(one.conflicts.cbegin(), one.conflicts.cend(), [&other](const QString &c) { return meets(other, c); });
    };
    return against(a, b) || against(b, a);
}

QString bareName(const QString &dependency)
{
    qsizetype end = 0;
    while (end < dependency.size() && dependency.at(end) != QLatin1Char('<') && dependency.at(end) != QLatin1Char('>') && dependency.at(end) != QLatin1Char('=')
           && dependency.at(end) != QLatin1Char(':') && !dependency.at(end).isSpace())
        ++end;
    return dependency.left(end);
}

QDateTime Package::buildDate() const
{
    return date(built);
}

QDateTime Package::installDate() const
{
    return date(installedOn);
}

QList<Package> parsePackages(const QByteArray &out)
{
    QList<Package> packages;
    Package p;
    bool any = false;
    const auto close = [&] {
        if (any && isName(p.name)) {
            p.description = plainText(p.description);
            packages.append(p);
        }
        p = Package();
        any = false;
    };
    QByteArray key;
    for (qsizetype at = 0; at < out.size();) {
        qsizetype end = out.indexOf('\n', at);
        if (end < 0)
            end = out.size();
        const QByteArrayView row(out.constData() + at, end - at);
        at = end + 1;
        if (row.isEmpty()) {
            close();
            continue;
        }
        QString value;
        const qsizetype colon = row.indexOf(" : ");
        const bool field = row.at(0) != ' ' && colon > 0;
        if (field) {
            key = row.first(colon).trimmed().toByteArray();
            value = QString::fromUtf8(row.sliced(colon + 3)).trimmed();
        } else if (key == "Optional Deps") {
            value = QString::fromUtf8(row).trimmed();
        } else {
            continue;
        }
        any = true;
        if (key == "Repository")
            p.repo = value;
        else if (key == "Name")
            p.name = value;
        else if (key == "Version")
            p.version = plainText(value);
        else if (key == "Description")
            p.description = value;
        else if (key == "URL")
            p.url = value; // shown only when it is https (sources.cpp)
        else if (key == "Licenses")
            p.licenses = list(value);
        else if (key == "Groups")
            p.groups = list(value);
        else if (key == "Provides")
            p.provides = list(value);
        else if (key == "Depends On")
            p.depends = list(value);
        else if (key == "Required By")
            p.requiredBy = list(value);
        else if (key == "Optional For")
            p.optionalFor = list(value);
        else if (key == "Conflicts With")
            p.conflicts = list(value);
        else if (key == "Optional Deps" && value != QLatin1String("None"))
            p.optDepends.append(plainText(value));
        else if (key == "Download Size")
            p.downloadSize = store::parseSize(value);
        else if (key == "Installed Size")
            p.installedSize = store::parseSize(value);
        else if (key == "Build Date")
            p.built = value;
        else if (key == "Install Date")
            p.installedOn = value;
        else if (key == "Install Reason")
            p.explicitly = value.startsWith(QLatin1String("Explicitly"));
    }
    close();
    return packages;
}

Packages::Packages(const QString &pacman)
    : m_pacman(pacman)
{
}

const QList<Package> &Packages::repositories()
{
    if (!m_syncRead) {
        m_syncRead = true;
        store::ChildOptions options;
        options.maxOut = kMaxOut;
        const store::ChildResult r = store::runChild(m_pacman, {QStringLiteral("-Si")}, options);
        if (r.ok())
            m_sync = parsePackages(r.out);
        for (int i = 0; i < m_sync.size(); ++i) {
            if (!m_syncByName.contains(m_sync.at(i).name))
                m_syncByName.insert(m_sync.at(i).name, i);
        }
    }
    return m_sync;
}

const QList<Package> &Packages::installed()
{
    if (!m_localRead) {
        m_localRead = true;
        store::ChildOptions options;
        options.maxOut = kMaxOut;
        const store::ChildResult r = store::runChild(m_pacman, {QStringLiteral("-Qi")}, options);
        if (r.ok())
            m_local = parsePackages(r.out);
        for (int i = 0; i < m_local.size(); ++i)
            m_localByName.insert(m_local.at(i).name, i);
    }
    return m_local;
}

const Package *Packages::inRepositories(const QString &name)
{
    repositories();
    const auto it = m_syncByName.constFind(name);
    return it == m_syncByName.cend() ? nullptr : &m_sync.at(*it);
}

const Package *Packages::installedPackage(const QString &name)
{
    installed();
    const auto it = m_localByName.constFind(name);
    return it == m_localByName.cend() ? nullptr : &m_local.at(*it);
}

QStringList Packages::providers(const QString &what)
{
    QStringList out;
    for (const Package &p : repositories()) {
        if (p.name == what || out.contains(p.name))
            continue;
        for (const QString &provided : p.provides) {
            if (bareName(provided) == what) {
                out.append(p.name);
                break;
            }
        }
    }
    return out;
}

QStringList Packages::group(const QString &name)
{
    QStringList out;
    for (const Package &p : repositories()) {
        if (p.groups.contains(name) && !out.contains(p.name))
            out.append(p.name);
    }
    return out;
}

} // namespace grassfield::land
