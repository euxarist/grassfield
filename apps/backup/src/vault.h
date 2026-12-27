// The keys of the backups in the Vault (Secret Service through libsecret, ADR-0104 section 4): one item per destination, holding the key
// and, for an S3 server, its identifiers. Nothing here writes a secret to a file or a log.
#pragma once

#include <QString>

namespace grassfield::backup::vault {

struct Secret {
    QString key;
    QString accessKey, secretKey; // s3
    QString password;             // smb, webdav
};

// `mayAsk`: the Vault may ask the person to unlock it; without it a locked Vault is a failure (a scheduled run asks nothing).
bool read(const QString &destination, bool mayAsk, Secret *secret);
bool write(const QString &destination, const QString &name, const Secret &secret);
void remove(const QString &destination);

} // namespace grassfield::backup::vault
