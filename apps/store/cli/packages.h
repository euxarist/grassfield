// pacman's databases as `grassland` reads them (docs/specs/grassland.md): every record of `pacman -Si` (what the repositories have) and of
// `pacman -Qi` (what is installed), as the user, without a lock. One read of each per run, only when something needs it: the
// repositories' 15,800 records take about 0.4 s. The parser is pure (LC_ALL=C output).
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace grassfield::land {

struct Package {
    QString repo; // "" for an installed one's own record
    QString name, version, description, url;
    QStringList licenses, groups, provides, depends, requiredBy, optionalFor, conflicts;
    QStringList optDepends; // "name: why"
    qint64 downloadSize = -1, installedSize = -1; // bytes
    QString built, installedOn; // as pacman writes them: read only when shown, since parsing 15,800 dates takes two seconds
    QDateTime buildDate() const;
    QDateTime installDate() const;
    bool explicitly = false; // installed because it was asked for, not because another package needs it
};
// Whether `wanted`, a need or a conflict ("foo", "foo<2"), is met by the package: by its name or by what it provides, versions compared as
// pacman does (vercmp).
bool meets(const Package &p, const QString &wanted);
// Whether the two cannot both be installed: either one may say so.
bool inConflict(const Package &a, const Package &b);

// Every record, in the order pacman gives them; one without a valid name is left out.
QList<Package> parsePackages(const QByteArray &out);
// "libreadline.so=8-64", "qt6-base>=6.8" -> the name alone.
QString bareName(const QString &dependency);

class Packages
{
public:
    explicit Packages(const QString &pacman);

    const QList<Package> &repositories(); // the first of a name is the one pacman installs
    const QList<Package> &installed();
    const Package *inRepositories(const QString &name);
    const Package *installedPackage(const QString &name);
    // The packages of the repositories that provide `what` (a name, never a version), other than one of that name.
    QStringList providers(const QString &what);
    // The members of a group of the repositories, in order.
    QStringList group(const QString &name);
    bool readable() { return !repositories().isEmpty(); }

private:
    QString m_pacman;
    bool m_syncRead = false, m_localRead = false;
    QList<Package> m_sync, m_local;
    QHash<QString, int> m_syncByName, m_localByName;
};

} // namespace grassfield::land
