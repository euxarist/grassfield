#pragma once

// The certificate this computer shows to the phone (docs/specs/phone-camera.md, "The certificate"): made here, signed by itself, kept with its
// key for the person alone, so that a phone that went past the warning once meets the same one again.

#include <QSslCertificate>
#include <QSslKey>
#include <QString>
#include <QStringList>

#include <optional>

namespace grassfield::phonecamera {

struct Identity {
    QSslCertificate certificate;
    QSslKey key;
};

// The one of `folder` (certificate.pem and key.pem), or a new one when there is none, when it cannot be read as ours or when it ends within a
// month. The folder is 0700 and both files 0600. `addresses`: written in a new one. nullopt when it cannot be made or kept.
std::optional<Identity> identity(const QString &folder, const QStringList &addresses);

// The first bytes of its SHA-256 fingerprint as browsers write it, "3F:A2:…".
QString shortFingerprint(const QSslCertificate &certificate);

} // namespace grassfield::phonecamera
