// What a passkey is, for every part of grassfield-passkeys (docs/specs/passkeys.md; ADR-0117).
#pragma once

#include "cbor.h"

#include <cstdint>
#include <string>

#include <openssl/crypto.h>

namespace grassfield::passkeys {

// Bytes that are wiped when they go.
class SecretBytes
{
public:
    SecretBytes() = default;
    explicit SecretBytes(Bytes bytes)
        : m_bytes(std::move(bytes))
    {
    }
    SecretBytes(SecretBytes &&other) noexcept
        : m_bytes(std::move(other.m_bytes))
    {
        other.m_bytes.clear();
    }
    SecretBytes &operator=(SecretBytes &&other) noexcept
    {
        wipe();
        m_bytes = std::move(other.m_bytes);
        other.m_bytes.clear();
        return *this;
    }
    SecretBytes(const SecretBytes &) = delete;
    SecretBytes &operator=(const SecretBytes &) = delete;
    ~SecretBytes() { wipe(); }

    const Bytes &get() const { return m_bytes; }
    bool empty() const { return m_bytes.empty(); }

private:
    void wipe()
    {
        if (!m_bytes.empty())
            OPENSSL_cleanse(m_bytes.data(), m_bytes.size());
        m_bytes.clear();
    }
    Bytes m_bytes;
};

inline constexpr std::size_t kCredentialSize = 32;

// Everything but the key. The names are what the site gave: text to show, never to believe.
struct Account {
    Bytes credential; // 32 random bytes: they say nothing of the account
    Bytes user; // the site's own number for the account
    std::string name;
    std::string displayName;
    std::string title; // the person's own name for it, empty until they give one
    std::uint64_t created = 0; // seconds since 1970
};

} // namespace grassfield::passkeys
