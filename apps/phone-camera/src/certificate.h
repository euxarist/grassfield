#pragma once

// The certificate this computer shows to the phone (docs/specs/phone-camera.md, "The certificate"): made here, signed by itself, kept with its
// key for the person alone, so that a phone that went past the warning once meets the same one again at the same address. One for each address:
// what is shown on one network says nothing of another.

#include <QHostAddress>
#include <QSslCertificate>
#include <QSslKey>
#include <QString>

#include <optional>

namespace grassfield::phonecamera {

struct Identity {
    QSslCertificate certificate;
    QSslKey key;
};

// The one of `folder` for this IPv4 address (ADDRESS.pem: it and its key), or a new one when there is none, when it cannot be read as ours or when
// it ends within a month. The folder is 0700 and the file 0600; those of the last dozen addresses are kept. nullopt when it cannot be made or kept.
std::optional<Identity> identity(const QString &folder, const QHostAddress &address);

// The first bytes of its SHA-256 fingerprint as browsers write it, "3F:A2:…".
QString shortFingerprint(const QSslCertificate &certificate);

} // namespace grassfield::phonecamera
