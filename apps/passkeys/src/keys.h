// ES256 with OpenSSL: a new key pair, and a signature (docs/specs/passkeys.md).
#pragma once

#include "passkey.h"

#include <array>
#include <optional>

namespace grassfield::passkeys {

struct KeyPair {
    SecretBytes key; // PKCS #8, DER
    std::array<std::uint8_t, 32> x{};
    std::array<std::uint8_t, 32> y{};
};

std::optional<KeyPair> newKeyPair();
// ECDSA with SHA-256, DER; empty when the key does not read as a P-256 key.
Bytes signWith(const SecretBytes &key, ByteView message);
Bytes sha256(ByteView data);
// From the system's generator; empty when it fails.
Bytes randomBytes(std::size_t size);

} // namespace grassfield::passkeys
