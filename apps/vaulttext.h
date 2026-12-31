// A secret as every Vault gives it back. One without a password (Omarchy's own) is a text file: from one session to the next "\" is an escape there, spaces at the start
// are gone, and a line break ends the secret, so that the file is refused whole. A secret that has none of these is kept as it is.
#pragma once

#include <QByteArray>

#include <algorithm>

namespace grassfield::apps {

inline constexpr QByteArrayView kVaultMark("base64url:");

inline QByteArray toVault(const QByteArray &secret)
{
    const bool plain = !secret.startsWith(' ') && !secret.startsWith(kVaultMark)
        && std::none_of(secret.cbegin(), secret.cend(), [](char c) { return c == '\\' || (static_cast<unsigned char>(c) < 0x20); });
    return plain ? secret : kVaultMark + secret.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

inline QByteArray fromVault(const QByteArray &text)
{
    return text.startsWith(kVaultMark) ? QByteArray::fromBase64(text.sliced(kVaultMark.size()), QByteArray::Base64UrlEncoding) : text;
}

} // namespace grassfield::apps
