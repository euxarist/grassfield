// A secret as every Vault gives it back. One without a password (Omarchy's own) is a text file: from one session to the next "\" is an escape there, spaces at the start
// are gone, and a line break ends the secret, so that the file is refused whole. Header-only, for the apps and bridges/prompter (docs/specs/passwords.md).
#pragma once

#include <QByteArray>
#include <QFile>
#include <QStandardPaths>
#include <QString>

#include <algorithm>

namespace grassfield::apps {

inline constexpr QByteArrayView kVaultMark("base64url:");

// A text file gives it back as it is.
inline bool keptByText(QByteArrayView secret)
{
    return !secret.startsWith(' ') && std::none_of(secret.cbegin(), secret.cend(), [](char c) { return c == '\\' || static_cast<unsigned char>(c) < 0x20; });
}

// Whether the Vault, where new secrets go, has no password. gnome-keyring has no word for it on the bus: its files say it (a text one starts with the name of a group,
// one with a password with "GnomeKeyring").
inline bool vaultIsText()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/keyrings/");
    QFile named(folder + QStringLiteral("default"));
    QString name = named.open(QIODevice::ReadOnly) ? QString::fromUtf8(named.read(256)).trimmed() : QString();
    if (name.isEmpty())
        name = QStringLiteral("login");
    QFile file(folder + name + QStringLiteral(".keyring"));
    if (name.contains(QLatin1Char('/')) || !file.open(QIODevice::ReadOnly))
        return false;
    for (QByteArray line = file.readLine(4096); !line.isEmpty(); line = file.readLine(4096))
        if (const QByteArray text = line.trimmed(); !text.isEmpty() && !text.startsWith('#'))
            return text == "[keyring]";
    return false;
}

// For what only Grassfield reads: a secret that a text file would change is written in base64url, after a mark.
inline QByteArray toVault(const QByteArray &secret)
{
    return keptByText(secret) && !secret.startsWith(kVaultMark) ? secret : kVaultMark + secret.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

inline QByteArray fromVault(const QByteArray &text)
{
    return text.startsWith(kVaultMark) ? QByteArray::fromBase64(text.sliced(kVaultMark.size()), QByteArray::Base64UrlEncoding) : text;
}

} // namespace grassfield::apps
