#include "network.h"

#include <QFile>
#include <QNetworkInterface>

#include <algorithm>
#include <array>
#include <utility>

namespace grassfield::phonecamera {

bool isHome(const QHostAddress &address)
{
    static const std::array<std::pair<QHostAddress, int>, 4> kNetworks{{{QHostAddress(QStringLiteral("10.0.0.0")), 8},
                                                                        {QHostAddress(QStringLiteral("172.16.0.0")), 12},
                                                                        {QHostAddress(QStringLiteral("192.168.0.0")), 16},
                                                                        {QHostAddress(QStringLiteral("169.254.0.0")), 16}}};
    return address.protocol() == QAbstractSocket::IPv4Protocol
        && std::any_of(kNetworks.cbegin(), kNetworks.cend(), [&address](const auto &n) { return address.isInSubnet(n.first, n.second); });
}

QString defaultInterface(const QByteArray &routes)
{
    QByteArray best;
    qint64 cost = -1;
    const QList<QByteArray> lines = routes.split('\n');
    for (const QByteArray &line : lines) {
        // Iface Destination Gateway Flags RefCnt Use Metric Mask
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() < 8 || parts.at(1) != "00000000" || parts.at(7) != "00000000")
            continue;
        const qint64 metric = parts.at(6).toLongLong();
        if (cost < 0 || metric < cost) {
            cost = metric;
            best = parts.first();
        }
    }
    return QString::fromLatin1(best);
}

bool isMobile(const QString &about)
{
    QFile file(about + QStringLiteral("/uevent"));
    return file.open(QIODevice::ReadOnly) && file.read(4096).split('\n').contains("DEVTYPE=wwan");
}

QList<Place> places()
{
    QFile routes(QStringLiteral("/proc/net/route"));
    const QString first = routes.open(QIODevice::ReadOnly) ? defaultInterface(routes.read(64 * 1024)) : QString();
    QList<Place> out;
    const QList<QNetworkInterface> all = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &card : all) {
        const auto flags = card.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) || flags.testFlag(QNetworkInterface::IsLoopBack)
            || flags.testFlag(QNetworkInterface::IsPointToPoint))
            continue;
        const QString about = QStringLiteral("/sys/class/net/") + card.name();
        if (isMobile(about))
            continue;
        const bool wireless = QFile::exists(about + QStringLiteral("/phy80211"));
        if (card.name() != first && !wireless && !QFile::exists(about + QStringLiteral("/device")))
            continue;
        const QList<QNetworkAddressEntry> entries = card.addressEntries();
        const auto at = std::find_if(entries.cbegin(), entries.cend(), [](const QNetworkAddressEntry &e) { return isHome(e.ip()); });
        if (at == entries.cend())
            continue;
        const Place place{at->ip(), wireless};
        if (card.name() == first)
            out.prepend(place);
        else
            out.append(place);
    }
    return out.mid(0, 4);
}

} // namespace grassfield::phonecamera
