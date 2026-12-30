#include "keys.h"

#include <algorithm>
#include <memory>

#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/x509.h>

namespace grassfield::passkeys {

namespace {

template<auto Free>
struct Freed {
    template<typename T>
    void operator()(T *p) const
    {
        Free(p);
    }
};
using Key = std::unique_ptr<EVP_PKEY, Freed<EVP_PKEY_free>>;
using Pkcs8 = std::unique_ptr<PKCS8_PRIV_KEY_INFO, Freed<PKCS8_PRIV_KEY_INFO_free>>;
using Digest = std::unique_ptr<EVP_MD_CTX, Freed<EVP_MD_CTX_free>>;

} // namespace

std::optional<KeyPair> newKeyPair()
{
    const Key key(EVP_EC_gen("P-256"));
    if (!key)
        return std::nullopt;
    std::array<std::uint8_t, 65> point{};
    std::size_t length = 0;
    if (EVP_PKEY_get_octet_string_param(key.get(), OSSL_PKEY_PARAM_PUB_KEY, point.data(), point.size(), &length) != 1 || length != point.size() || point[0] != 0x04)
        return std::nullopt;
    const Pkcs8 info(EVP_PKEY2PKCS8(key.get()));
    const int size = info ? i2d_PKCS8_PRIV_KEY_INFO(info.get(), nullptr) : 0;
    if (size <= 0)
        return std::nullopt;
    Bytes der(static_cast<std::size_t>(size));
    std::uint8_t *at = der.data();
    KeyPair pair;
    if (i2d_PKCS8_PRIV_KEY_INFO(info.get(), &at) != size)
        return std::nullopt;
    pair.key = SecretBytes(std::move(der));
    std::copy_n(point.begin() + 1, 32, pair.x.begin());
    std::copy_n(point.begin() + 33, 32, pair.y.begin());
    return pair;
}

Bytes signWith(const SecretBytes &secret, ByteView message)
{
    const std::uint8_t *at = secret.get().data();
    const long size = long(secret.get().size());
    const Pkcs8 info(size > 0 ? d2i_PKCS8_PRIV_KEY_INFO(nullptr, &at, size) : nullptr);
    if (!info || at != secret.get().data() + size)
        return {};
    const Key key(EVP_PKCS82PKEY(info.get()));
    std::array<char, 32> group{};
    if (!key || EVP_PKEY_get_group_name(key.get(), group.data(), group.size(), nullptr) != 1 || std::string_view(group.data()) != "prime256v1")
        return {};
    const Digest digest(EVP_MD_CTX_new());
    std::size_t length = 0;
    if (!digest || EVP_DigestSignInit(digest.get(), nullptr, EVP_sha256(), nullptr, key.get()) != 1
        || EVP_DigestSign(digest.get(), nullptr, &length, message.data(), message.size()) != 1)
        return {};
    Bytes signature(length);
    if (EVP_DigestSign(digest.get(), signature.data(), &length, message.data(), message.size()) != 1)
        return {};
    signature.resize(length);
    return signature;
}

Bytes sha256(ByteView data)
{
    Bytes digest(32);
    unsigned int length = 0;
    if (EVP_Digest(data.data(), data.size(), digest.data(), &length, EVP_sha256(), nullptr) != 1 || length != digest.size())
        return {};
    return digest;
}

Bytes randomBytes(std::size_t size)
{
    Bytes bytes(size);
    if (RAND_bytes(bytes.data(), int(size)) != 1)
        return {};
    return bytes;
}

} // namespace grassfield::passkeys
