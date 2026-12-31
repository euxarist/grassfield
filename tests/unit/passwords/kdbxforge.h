// KeePass files made by hand for the tests of Grassfield Passwords.
#pragma once

#include "kdbx.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QtEndian>

#include <openssl/evp.h>
#include <zlib.h>

namespace passwords::kdbx {

// The smallest function that the format takes: the tests make many files.
inline Kdf light(Kdf::Kind kind = Kdf::Argon2id)
{
    Kdf kdf;
    kdf.kind = kind;
    kdf.salt = QByteArray(32, 's');
    kdf.memory = 16 * 1024;
    kdf.passes = kind == Kdf::Aes ? 1000 : 1;
    kdf.lanes = 1;
    return kdf;
}

template<typename T>
QByteArray little(T value)
{
    QByteArray out(sizeof(T), '\0');
    qToLittleEndian(value, out.data());
    return out;
}

inline QByteArray field(quint8 type, const QByteArray &value)
{
    return char(type) + little(quint32(value.size())) + value;
}

inline QByteArray packed(const QByteArray &bytes)
{
    z_stream stream{};
    deflateInit2(&stream, 6, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    QByteArray out(qsizetype(deflateBound(&stream, uLong(bytes.size()))), '\0');
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(bytes.constData()));
    stream.avail_in = uInt(bytes.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(out.size());
    deflate(&stream, Z_FINISH);
    out.truncate(qsizetype(stream.total_out));
    deflateEnd(&stream);
    return out;
}

// A file made by hand, from the format's description and not with the code under test (but for its key): any header, any content, and codes that hold.
struct Forge
{
    quint32 version = 0x00040000;
    QByteArray cipher = QByteArray::fromHex("31c1f2e6bf714350be5805216afc5aff");
    quint32 compression = 0;
    QByteArray kdf = writeKdf(light());
    QByteArray more; // fields of the header after ours
    QByteArray inner = field(1, little(quint32(3))) + field(2, QByteArray(64, 'k')) + field(0, {});

    QByteArray seal(const QByteArray &xml, const QByteArray &password = "word") const
    {
        const auto hash = [](QCryptographicHash::Algorithm kind, const QByteArray &bytes) { return QCryptographicHash::hash(bytes, kind); };
        const QByteArray seed(32, 'm'), iv(16, 'i'), key = makeKey(light(), password);
        const QByteArray header = little(quint32(0x9aa2d903)) + little(quint32(0xb54bfb67)) + little(version) + field(2, cipher) + field(3, little(compression)) + field(4, seed) + field(7, iv) + field(11, kdf) + more
            + field(0, "\r\n\r\n");
        QByteArray text = inner + xml;
        if (compression == 1)
            text = packed(text);
        QByteArray hidden(text.size() + 16, '\0');
        int first = 0, last = 0;
        EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
        const QByteArray cipherKey = hash(QCryptographicHash::Sha256, seed + key);
        EVP_EncryptInit_ex(context, EVP_aes_256_cbc(), nullptr, reinterpret_cast<const unsigned char *>(cipherKey.constData()), reinterpret_cast<const unsigned char *>(iv.constData()));
        EVP_EncryptUpdate(context, reinterpret_cast<unsigned char *>(hidden.data()), &first, reinterpret_cast<const unsigned char *>(text.constData()), int(text.size()));
        EVP_EncryptFinal_ex(context, reinterpret_cast<unsigned char *>(hidden.data()) + first, &last);
        EVP_CIPHER_CTX_free(context);
        hidden.truncate(first + last);
        const QByteArray base = hash(QCryptographicHash::Sha512, seed + key + '\1');
        const auto code = [&](quint64 index, const QByteArray &bytes) {
            return QMessageAuthenticationCode::hash(bytes, hash(QCryptographicHash::Sha512, little(index) + base), QCryptographicHash::Sha256);
        };
        const auto block = [&](quint64 index, const QByteArray &bytes) {
            const QByteArray size = little(quint32(bytes.size()));
            return code(index, little(index) + size + bytes) + size + bytes;
        };
        return header + hash(QCryptographicHash::Sha256, header) + code(~0ull, header) + block(0, hidden) + block(1, {});
    }
};

inline QByteArray document(const QByteArray &meta = {}, const QByteArray &group = {}, const QByteArray &before = {})
{
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>" + before + "<KeePassFile><Meta><Generator>x</Generator>" + meta + "</Meta><Root><Group><UUID>AAAAAAAAAAAAAAAAAAAAAQ==</UUID><Name>top</Name>" + group
        + "</Group><DeletedObjects/></Root></KeePassFile>";
}

} // namespace passwords::kdbx
