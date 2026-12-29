// The names a person from Fedora types (docs/specs/grassland.md GL11, GL38): /usr/share/grassfield/store/fedora-names.json
// (packaging/store/fedora-names.json) gives Arch's name for Fedora's, the members of its groups, and the package of a command; rules
// cover the families of names (<name>-devel, python3-<name>...). Pure: who asks says which names Arch has. Every name of the table
// is checked against Arch's repositories by scripts/dev/fedora-names.py --check.
#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace grassfield::land {

struct FedoraNames {
    QHash<QString, QStringList> names;  // httpd -> apache; more than one: the person chooses
    struct Group {
        QString title, titleFr;
        QStringList packages;
    };
    QHash<QString, Group> groups;       // development-tools -> base-devel
    QHash<QString, QString> commands;   // convert -> imagemagick: a command its package is not named after
    bool isEmpty() const { return names.isEmpty(); }
};

// The file's three objects, version 1; an entry with a name that is not a package's is dropped.
FedoraNames parseFedoraNames(const QByteArray &json);

// "firefox.x86_64" -> "firefox"; ".i686" -> "lib32-<name>"; a version ("bash-5.3.9-3.fc43") is not a name and stays.
QString withoutArchitecture(const QString &name);

// Fedora's name read as Arch's: the table, then the rules, each only when `known` says that Arch has the answer. nullopt when neither
// says anything. The names it gives are never a guess by likeness.
std::optional<QStringList> fromFedora(const QString &name, const FedoraNames &table, const std::function<bool(const QString &)> &known);

// The names of `names` nearest to `typed`, the nearest first: one or two letters away, or one that begins with it. For the person to
// read, never used for them.
QStringList nearest(const QString &typed, const QStringList &names, int limit = 5);

// The id of the group a person means: "@Development-Tools", "^development-tools", Fedora's title "Development Tools" in either language.
// What no group is called comes back in small letters.
QString groupId(const QString &typed, const FedoraNames &table);

} // namespace grassfield::land
