#pragma once

// The addresses of this computer that a phone at home can reach (docs/specs/phone-camera.md, "Where it listens").

#include <QHostAddress>
#include <QList>
#include <QString>

namespace grassfield::phonecamera {

struct Place {
    QHostAddress address;
    bool wireless = false;
};

// A private or link-local IPv4 address: the networks that Connect's helper lets in (packaging/connect/grassfield-connect-helper).
bool isHome(const QHostAddress &address);

// The interface that the default route goes through, from the text of /proc/net/route; "" for none.
QString defaultInterface(const QByteArray &routes);

// Whether the interface of `about` (/sys/class/net/NAME) is a modem of a mobile network: its address may look like a home's.
bool isMobile(const QString &about);

// The addresses of the network cards that are up, the default route's first, four at most. Never the loopback, a tunnel, a mobile network, or the bridge
// of a container or a virtual machine, unless the default route goes through that bridge.
QList<Place> places();

} // namespace grassfield::phonecamera
