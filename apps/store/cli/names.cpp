#include "names.h"

#include "catalog.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QRegularExpression>

#include <algorithm>

namespace grassfield::land {

namespace {

QStringList packageNames(const QJsonValue &value)
{
    QStringList out;
    const QJsonArray list = value.isString() ? QJsonArray{value} : value.toArray();
    for (const QJsonValue &v : list) {
        if (!store::isPackageName(v.toString()))
            return {};
        out.append(v.toString());
    }
    return out;
}

// The letters to change, add, drop or swap to go from one word to the other, `most` + 1 when there are more.
int distance(const QString &a, const QString &b, int most)
{
    if (qAbs(a.size() - b.size()) > most)
        return most + 1;
    QList<int> before, row, next;
    for (int j = 0; j <= b.size(); ++j)
        row.append(j);
    for (int i = 1; i <= a.size(); ++i) {
        next = {i};
        for (int j = 1; j <= b.size(); ++j) {
            int cost = std::min({row.at(j) + 1, next.at(j - 1) + 1, row.at(j - 1) + (a.at(i - 1) == b.at(j - 1) ? 0 : 1)});
            if (i > 1 && j > 1 && a.at(i - 1) == b.at(j - 2) && a.at(i - 2) == b.at(j - 1))
                cost = qMin(cost, before.at(j - 2) + 1);
            next.append(cost);
        }
        before = row;
        row = next;
    }
    return row.constLast();
}

} // namespace

FedoraNames parseFedoraNames(const QByteArray &json)
{
    FedoraNames out;
    const QJsonObject top = QJsonDocument::fromJson(json).object();
    if (top.value(QStringLiteral("version")).toInt() != 1)
        return out;
    const QJsonObject names = top.value(QStringLiteral("names")).toObject();
    for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
        if (const QStringList to = packageNames(it.value()); !to.isEmpty())
            out.names.insert(it.key().toLower(), to);
    }
    const QJsonObject groups = top.value(QStringLiteral("groups")).toObject();
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
        const QJsonObject g = it.value().toObject();
        FedoraNames::Group group{g.value(QStringLiteral("title")).toString(), g.value(QStringLiteral("titleFr")).toString(), packageNames(g.value(QStringLiteral("packages")))};
        if (!group.packages.isEmpty())
            out.groups.insert(it.key().toLower(), group);
    }
    const QJsonObject commands = top.value(QStringLiteral("commands")).toObject();
    for (auto it = commands.constBegin(); it != commands.constEnd(); ++it) {
        if (store::isPackageName(it.value().toString()))
            out.commands.insert(it.key(), it.value().toString());
    }
    return out;
}

QString withoutArchitecture(const QString &name)
{
    for (const QLatin1String arch : {QLatin1String(".x86_64"), QLatin1String(".noarch"), QLatin1String(".aarch64")}) {
        if (name.endsWith(arch) && name.size() > arch.size())
            return name.chopped(arch.size());
    }
    if (name.endsWith(QLatin1String(".i686")) && name.size() > 5)
        return QStringLiteral("lib32-") + name.chopped(5);
    return name;
}

std::optional<QStringList> fromFedora(const QString &typed, const FedoraNames &table, const std::function<bool(const QString &)> &known)
{
    const QString name = typed.toLower();
    if (const auto it = table.names.constFind(name); it != table.names.cend()) {
        QStringList to;
        for (const QString &n : *it) {
            if (known(n))
                to.append(n);
        }
        if (!to.isEmpty())
            return to;
    }
    // The families. A rule gives names in the order to try; the first Arch has is the answer.
    struct Rule {
        const char *from;
        QStringList to; // \1 is what the first parentheses hold
    };
    static const QList<Rule> rules{
        {"^java-([0-9]+)-openjdk-devel$", {QStringLiteral("jdk\\1-openjdk")}},
        {"^java-([0-9]+)-openjdk(?:-headless)?$", {QStringLiteral("jre\\1-openjdk")}},
        {"^python3?-(.+)-devel$", {QStringLiteral("python-\\1")}},
        {"^python3-(.+)$", {QStringLiteral("python-\\1")}},
        {"^rubygem-(.+)$", {QStringLiteral("ruby-\\1")}},
        {"^qt6-qt(.+?)(?:-devel)?$", {QStringLiteral("qt6-\\1")}},
        {"^qt5-qt(.+?)(?:-devel)?$", {QStringLiteral("qt5-\\1")}},
        {"^gstreamer1-plugins?-(.+?)(?:-free|-freeworld)?(?:-devel)?$", {QStringLiteral("gst-plugins-\\1"), QStringLiteral("gst-plugin-\\1")}},
        {"^google-noto-(.+)-fonts$", {QStringLiteral("noto-fonts-\\1"), QStringLiteral("noto-fonts")}},
        {"^(.+)-fonts$", {QStringLiteral("ttf-\\1"), QStringLiteral("otf-\\1")}},
        {"^texlive-scheme-(.+)$", {QStringLiteral("texlive-\\1"), QStringLiteral("texlive-meta")}},
        {"^(.+)-devel$", {QStringLiteral("\\1"), QStringLiteral("lib\\1")}},
        {"^(.+)-headless$", {QStringLiteral("\\1")}},
        {"^(.+)-(?:libs|common|core|enhanced)$", {QStringLiteral("\\1")}},
    };
    for (const Rule &rule : rules) {
        const QRegularExpressionMatch m = QRegularExpression(QString::fromLatin1(rule.from)).match(name);
        if (!m.hasMatch())
            continue;
        for (QString to : rule.to) {
            to.replace(QStringLiteral("\\1"), m.captured(1));
            if (known(to))
                return QStringList{to};
            // The table knows the family's own name too (httpd-devel: apache).
            if (const auto it = table.names.constFind(to); it != table.names.cend() && it->size() == 1 && known(it->constFirst()))
                return *it;
        }
    }
    return std::nullopt;
}

QString groupId(const QString &typed, const FedoraNames &table)
{
    QString name = typed.toLower();
    while (name.startsWith(QLatin1Char('@')) || name.startsWith(QLatin1Char('^')))
        name.remove(0, 1);
    if (table.groups.contains(name))
        return name;
    if (const QString joined = name.simplified().replace(QLatin1Char(' '), QLatin1Char('-')); table.groups.contains(joined))
        return joined;
    for (auto it = table.groups.cbegin(); it != table.groups.cend(); ++it) {
        if (it->title.toLower() == name || it->titleFr.toLower() == name)
            return it.key();
    }
    return name;
}

QStringList nearest(const QString &typed, const QStringList &names, int limit)
{
    const QString word = typed.toLower();
    if (word.size() < 3)
        return {};
    const int most = word.size() >= 8 ? 2 : 1;
    QList<std::pair<int, QString>> found;
    for (const QString &name : names) {
        const int d = distance(word, name, most);
        if (d <= most)
            found.append({d, name});
        else if (name.startsWith(word))
            found.append({most + 1 + int(name.size() - word.size()), name});
    }
    std::sort(found.begin(), found.end());
    QStringList out;
    for (const auto &[d, name] : std::as_const(found)) {
        if (out.size() >= limit)
            break;
        if (!out.contains(name))
            out.append(name);
    }
    return out;
}

} // namespace grassfield::land
