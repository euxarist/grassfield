#include "kdbx.h"

#include "passwordlogic.h"

#include <QDateTime>
#include <QXmlStreamReader>
#include <QtEndian>

#include <algorithm>
#include <cstring>

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/sha.h>
#include <zlib.h>

namespace passwords::kdbx {

namespace {

constexpr quint32 kSignature1 = 0x9aa2d903, kSignature2 = 0xb54bfb67, kOldSignature2 = 0xb54bfb65;
constexpr quint32 kMajor = 4, kMinor = 1; // the last version whose parts are all known here
constexpr int kMaxHeaderField = 1024 * 1024;

const QByteArray kAes = QByteArray::fromHex("31c1f2e6bf714350be5805216afc5aff");
const QByteArray kChaCha = QByteArray::fromHex("d6038a2b8b6f4cb5a524339a31dbb59a");
const QByteArray kArgon2d = QByteArray::fromHex("ef636ddf8c29444b91f7a9a403e30a0c");
const QByteArray kArgon2id = QByteArray::fromHex("9e298b1956db4773b23dfc3ec6f0a1e6");
const QByteArray kAesKdf = QByteArray::fromHex("c9d9f39a628a4460bf740d08c18a4fea");
const QByteArray kAesKdf4 = QByteArray::fromHex("7c02bb8279a74ac0927d114a00648238");

// The fields of the header, then those that stand before the XML.
enum Field : quint8 { End = 0, Cipher = 2, Compression = 3, MasterSeed = 4, Iv = 7, KdfParameters = 11 };
enum Inner : quint8 { InnerEnd = 0, StreamId = 1, StreamKey = 2, InnerBinary = 3 };
constexpr quint32 kSalsa20 = 2, kChaCha20 = 3;

const QString kProtected = QStringLiteral("Protected");

// Bytes that are overwritten when they go.
struct Clean
{
    QByteArray bytes;
    ~Clean() { wipe(bytes); }
};

void clean(QByteArray &bytes)
{
    if (!bytes.isEmpty())
        OPENSSL_cleanse(bytes.data(), size_t(bytes.size()));
    bytes.clear();
}

QByteArray random(int size)
{
    QByteArray out(size, Qt::Uninitialized);
    return systemRandom(out.data(), size_t(size)) ? out : QByteArray();
}

template<typename... Parts>
QByteArray sha256(const Parts &...parts)
{
    QByteArray out(32, '\0');
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    EVP_DigestInit_ex(context, EVP_sha256(), nullptr);
    (EVP_DigestUpdate(context, parts.constData(), size_t(parts.size())), ...);
    EVP_DigestFinal_ex(context, reinterpret_cast<unsigned char *>(out.data()), nullptr);
    EVP_MD_CTX_free(context);
    return out;
}

template<typename... Parts>
QByteArray sha512(const Parts &...parts)
{
    QByteArray out(64, '\0');
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    EVP_DigestInit_ex(context, EVP_sha512(), nullptr);
    (EVP_DigestUpdate(context, parts.constData(), size_t(parts.size())), ...);
    EVP_DigestFinal_ex(context, reinterpret_cast<unsigned char *>(out.data()), nullptr);
    EVP_MD_CTX_free(context);
    return out;
}

template<typename T>
QByteArray little(T value)
{
    QByteArray out(sizeof(T), '\0');
    qToLittleEndian(value, out.data());
    return out;
}

QByteArray hmac(const QByteArray &key, const QByteArray &text)
{
    QByteArray out(32, '\0');
    unsigned int size = 32;
    HMAC(EVP_sha256(), key.constData(), int(key.size()), reinterpret_cast<const unsigned char *>(text.constData()), size_t(text.size()),
         reinterpret_cast<unsigned char *>(out.data()), &size);
    return out;
}

bool equal(const QByteArray &a, const QByteArray &b)
{
    return a.size() == b.size() && CRYPTO_memcmp(a.constData(), b.constData(), size_t(a.size())) == 0;
}

// Each block has a key of its own; the header has the one of the number no block has.
QByteArray codeOf(quint64 index, const QByteArray &base, const QByteArray &text)
{
    Clean key{sha512(little(index), base)};
    return hmac(key.bytes, text);
}

// The whole of `text` through one cipher. Empty: it did not go (a wrong end), or nothing was asked for.
QByteArray cipher(const EVP_CIPHER *kind, const QByteArray &key, const QByteArray &iv, const QByteArray &text, bool encrypt, bool *ok)
{
    *ok = false;
    if (key.size() != EVP_CIPHER_get_key_length(kind) || iv.size() != EVP_CIPHER_get_iv_length(kind))
        return {};
    QByteArray out(text.size() + 32, Qt::Uninitialized);
    EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
    int first = 0, last = 0;
    *ok = EVP_CipherInit_ex(context, kind, nullptr, reinterpret_cast<const unsigned char *>(key.constData()), reinterpret_cast<const unsigned char *>(iv.constData()), encrypt) == 1
        && EVP_CipherUpdate(context, reinterpret_cast<unsigned char *>(out.data()), &first, reinterpret_cast<const unsigned char *>(text.constData()), int(text.size())) == 1
        && EVP_CipherFinal_ex(context, reinterpret_cast<unsigned char *>(out.data()) + first, &last) == 1;
    EVP_CIPHER_CTX_free(context);
    if (!*ok) {
        clean(out);
        return {};
    }
    out.truncate(first + last);
    return out;
}

QByteArray body(const QByteArray &id, const QByteArray &key, const QByteArray &iv, const QByteArray &text, bool encrypt, bool *ok)
{
    if (id == kAes)
        return cipher(EVP_aes_256_cbc(), key, iv, text, encrypt, ok);
    // OpenSSL's nonce begins with the counter, which begins at 0.
    return cipher(EVP_chacha20(), key, iv.size() == 12 ? little(quint32(0)) + iv : QByteArray(), text, encrypt, ok);
}

QByteArray gunzip(const QByteArray &bytes, Error *error)
{
    QByteArray out;
    z_stream stream{};
    *error = Error::Damaged;
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK)
        return out;
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(bytes.constData()));
    stream.avail_in = uInt(bytes.size());
    int state = Z_OK;
    Clean piece{QByteArray(256 * 1024, Qt::Uninitialized)};
    while (state == Z_OK) {
        stream.next_out = reinterpret_cast<Bytef *>(piece.bytes.data());
        stream.avail_out = uInt(piece.bytes.size());
        state = inflate(&stream, Z_NO_FLUSH);
        const qsizetype got = piece.bytes.size() - qsizetype(stream.avail_out);
        if (out.size() + got > kMaxInner) {
            *error = Error::TooBig;
            state = Z_MEM_ERROR;
            break;
        }
        out.append(piece.bytes.constData(), got);
        if (state == Z_BUF_ERROR || (state == Z_OK && got == 0 && stream.avail_in == 0))
            break;
    }
    inflateEnd(&stream);
    if (state == Z_STREAM_END)
        *error = Error::None;
    else
        clean(out);
    return out;
}

QByteArray gzip(const QByteArray &bytes)
{
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return {};
    QByteArray out(qsizetype(deflateBound(&stream, uLong(bytes.size()))), Qt::Uninitialized);
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(bytes.constData()));
    stream.avail_in = uInt(bytes.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(out.size());
    const int state = deflate(&stream, Z_FINISH);
    out.truncate(qsizetype(stream.total_out));
    deflateEnd(&stream);
    return state == Z_STREAM_END ? out : QByteArray();
}

// The bytes that hide the protected values inside the XML, one after the other in the order of the document.
class Stream
{
public:
    Stream(quint32 id, const QByteArray &key)
        : m_salsa(id == kSalsa20)
    {
        if (m_salsa) {
            m_key = sha256(key);
            return;
        }
        Clean both{sha512(key)};
        m_context = EVP_CIPHER_CTX_new();
        const QByteArray nonce = little(quint32(0)) + both.bytes.mid(32, 12);
        EVP_EncryptInit_ex(m_context, EVP_chacha20(), nullptr, reinterpret_cast<const unsigned char *>(both.bytes.constData()), reinterpret_cast<const unsigned char *>(nonce.constData()));
    }
    ~Stream()
    {
        EVP_CIPHER_CTX_free(m_context);
        clean(m_key);
        clean(m_block);
    }
    Stream(const Stream &) = delete;

    QByteArray pass(const QByteArray &text)
    {
        QByteArray out(text.size(), '\0');
        if (!m_salsa) {
            int size = 0;
            if (!text.isEmpty())
                EVP_EncryptUpdate(m_context, reinterpret_cast<unsigned char *>(out.data()), &size, reinterpret_cast<const unsigned char *>(text.constData()), int(text.size()));
            return out;
        }
        for (qsizetype i = 0; i < text.size(); ++i) {
            if (m_at == m_block.size())
                next();
            out[i] = char(text.at(i) ^ m_block.at(m_at++));
        }
        return out;
    }

private:
    // Salsa20 (D. J. Bernstein), with the fixed nonce of the format: some programs still write it.
    void next()
    {
        static const quint8 nonce[8] = {0xe8, 0x30, 0x09, 0x4b, 0x97, 0x20, 0x5d, 0x2a};
        quint32 in[16], x[16];
        const auto word = [](const void *from) { return qFromLittleEndian<quint32>(from); };
        const char *key = m_key.constData();
        in[0] = 0x61707865, in[5] = 0x3320646e, in[10] = 0x79622d32, in[15] = 0x6b206574;
        for (int i = 0; i < 4; ++i) {
            in[1 + i] = word(key + 4 * i);
            in[11 + i] = word(key + 16 + 4 * i);
        }
        in[6] = word(nonce), in[7] = word(nonce + 4), in[8] = quint32(m_count), in[9] = quint32(m_count >> 32);
        ++m_count;
        std::memcpy(x, in, sizeof x);
        const auto turn = [&x](int a, int b, int c, int d) {
            const auto left = [](quint32 v, int by) { return (v << by) | (v >> (32 - by)); };
            x[b] ^= left(x[a] + x[d], 7);
            x[c] ^= left(x[b] + x[a], 9);
            x[d] ^= left(x[c] + x[b], 13);
            x[a] ^= left(x[d] + x[c], 18);
        };
        for (int i = 0; i < 10; ++i) {
            turn(0, 4, 8, 12), turn(5, 9, 13, 1), turn(10, 14, 2, 6), turn(15, 3, 7, 11);
            turn(0, 1, 2, 3), turn(5, 6, 7, 4), turn(10, 11, 8, 9), turn(15, 12, 13, 14);
        }
        m_block.resize(64);
        for (int i = 0; i < 16; ++i)
            qToLittleEndian(x[i] + in[i], m_block.data() + 4 * i);
        m_at = 0;
    }

    bool m_salsa;
    EVP_CIPHER_CTX *m_context = nullptr;
    QByteArray m_key, m_block;
    qsizetype m_at = 0;
    quint64 m_count = 0;
};

// The XML ----------------------------------------------------------------------------------------

std::unique_ptr<Node> readXml(const QByteArray &bytes, Stream &stream, bool *known, Error *error)
{
    *error = Error::Damaged;
    QXmlStreamReader xml(bytes);
    // The names stay as they are written: nothing of the document is explained away before it is written back.
    xml.setNamespaceProcessing(false);
    std::unique_ptr<Node> root;
    std::vector<Node *> open;
    // The same few names come back in every entry: one copy of each.
    QHash<QString, QString> names;
    const auto name = [&names](QStringView text) {
        const QString own = text.toString();
        const auto it = names.constFind(own);
        return it != names.constEnd() ? *it : *names.insert(own, own);
    };
    int count = 0;
    while (!xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::StartElement: {
            if (++count > kMaxNodes || int(open.size()) >= kMaxDepth || names.size() > 10000) {
                *error = Error::TooBig;
                return nullptr;
            }
            auto node = std::make_unique<Node>(name(xml.qualifiedName()));
            for (const QXmlStreamAttribute &one : xml.attributes()) {
                node->attributes.append({name(one.qualifiedName()), one.value().toString()});
                node->isProtected = node->isProtected || (node->attributes.constLast().first == kProtected && one.value().compare(QLatin1String("true"), Qt::CaseInsensitive) == 0);
            }
            if (open.empty() && root)
                return nullptr;
            Node *at = node.get();
            if (open.empty())
                root = std::move(node);
            else
                open.back()->children.push_back(std::move(node));
            open.push_back(at);
            break;
        }
        case QXmlStreamReader::EndElement: {
            Node *node = open.back();
            open.pop_back();
            if (!node->children.empty()) {
                // Spaces between the elements are nobody's; words there, or a protected element with others inside, are not known here.
                if (node->isProtected || !node->text.trimmed().isEmpty())
                    *known = false;
                node->text.clear();
            } else if (node->isProtected) {
                const auto hidden = QByteArray::fromBase64Encoding(node->text.trimmed().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
                if (!hidden)
                    return nullptr;
                node->secret = stream.pass(*hidden);
                node->text.clear();
            }
            break;
        }
        case QXmlStreamReader::Characters:
            if (!open.empty())
                open.back()->text += xml.text();
            break;
        case QXmlStreamReader::Comment:
        case QXmlStreamReader::ProcessingInstruction:
            *known = false;
            break;
        // No program that writes this format declares a type or a name of its own.
        case QXmlStreamReader::DTD:
        case QXmlStreamReader::EntityReference:
            return nullptr;
        default:
            break;
        }
    }
    if (xml.hasError() || !root || root->name != QLatin1String("KeePassFile"))
        return nullptr;
    *error = Error::None;
    return root;
}

void escape(const QString &text, bool attribute, QByteArray *out)
{
    QString plain;
    plain.reserve(text.size());
    for (const QChar c : text) {
        switch (c.unicode()) {
        case '&':
            plain += QLatin1String("&amp;");
            break;
        case '<':
            plain += QLatin1String("&lt;");
            break;
        case '>':
            plain += QLatin1String("&gt;");
            break;
        case '"':
            plain += QLatin1String("&quot;");
            break;
        // (a reader makes a line feed of it otherwise)
        case '\r':
            plain += QLatin1String("&#13;");
            break;
        case '\n':
        case '\t':
            plain += attribute ? QStringLiteral("&#%1;").arg(int(c.unicode())) : QString(c);
            break;
        default:
            // (no document holds the other control characters; what was read has none)
            if (c.unicode() >= 0x20)
                plain += c;
        }
    }
    *out += plain.toUtf8();
}

void writeXml(const Node &node, Stream &stream, QByteArray *out)
{
    const QByteArray name = node.name.toUtf8();
    *out += '<' + name;
    for (const auto &[key, value] : node.attributes) {
        *out += ' ' + key.toUtf8() + "=\"";
        escape(value, true, out);
        *out += '"';
    }
    if (node.children.empty() && node.text.isEmpty() && node.secret.isEmpty()) {
        *out += "/>";
        return;
    }
    *out += '>';
    if (!node.children.empty()) {
        for (const auto &child : node.children)
            writeXml(*child, stream, out);
    } else if (node.isProtected) {
        *out += stream.pass(node.secret).toBase64();
    } else {
        escape(node.text, false, out);
    }
    *out += "</" + name + '>';
}

// A reader of fields within what is there.
class Bytes
{
public:
    explicit Bytes(const QByteArray &bytes)
        : m_bytes(bytes)
    {
    }
    template<typename T>
    bool number(T *out)
    {
        if (left() < qsizetype(sizeof(T)))
            return false;
        *out = qFromLittleEndian<T>(m_bytes.constData() + m_at);
        m_at += sizeof(T);
        return true;
    }
    bool take(quint32 size, QByteArray *out)
    {
        if (size > quint64(left()))
            return false;
        *out = m_bytes.mid(m_at, size);
        m_at += size;
        return true;
    }
    qsizetype left() const { return m_bytes.size() - m_at; }
    qsizetype at() const { return m_at; }

private:
    const QByteArray &m_bytes;
    qsizetype m_at = 0;
};

// The dictionary of the header: a type, a name and a value, over and over.
enum Type : quint8 { UInt32 = 0x04, UInt64 = 0x05, Bool = 0x08, Int32 = 0x0c, Int64 = 0x0d, String = 0x18, ByteArray = 0x42 };

bool readDictionary(const QByteArray &bytes, QHash<QByteArray, QPair<quint8, QByteArray>> *out)
{
    Bytes in(bytes);
    quint16 version = 0;
    if (!in.number(&version) || (version >> 8) != 1)
        return false;
    for (quint8 type = 0; in.number(&type);) {
        if (type == 0)
            return in.left() == 0;
        quint32 size = 0;
        QByteArray name, value;
        if (out->size() > 64 || !in.number(&size) || !in.take(size, &name) || !in.number(&size) || !in.take(size, &value))
            return false;
        out->insert(name, {type, value});
    }
    return false;
}

void writeItem(QByteArray *out, Type type, const char *name, const QByteArray &value)
{
    const QByteArray key(name);
    *out += char(type) + little(quint32(key.size())) + key + little(quint32(value.size())) + value;
}

} // namespace

// The tree ---------------------------------------------------------------------------------------

Node::~Node()
{
    clean(secret);
}

std::unique_ptr<Node> Node::clone() const
{
    auto out = std::make_unique<Node>(name, text);
    out->attributes = attributes;
    out->isProtected = isProtected;
    // A copy of its own: each one is overwritten when it goes.
    out->secret = QByteArray(secret.constData(), secret.size());
    out->children.reserve(children.size());
    for (const auto &child : children)
        out->children.push_back(child->clone());
    return out;
}

Node *Node::child(QLatin1StringView name) const
{
    const auto it = std::find_if(children.cbegin(), children.cend(), [&](const auto &child) { return child->name == name; });
    return it == children.cend() ? nullptr : it->get();
}

QString Node::value(QLatin1StringView name) const
{
    const Node *found = child(name);
    return found ? found->text : QString();
}

Node *Node::add(std::unique_ptr<Node> node, int at)
{
    Node *out = node.get();
    children.insert(at < 0 || at > int(children.size()) ? children.end() : children.begin() + at, std::move(node));
    return out;
}

void Node::set(QLatin1StringView name, const QString &text)
{
    Node *found = child(name);
    if (!found)
        found = add(name);
    found->text = text;
}

bool same(const Node &a, const Node &b)
{
    return a.name == b.name && a.text == b.text && a.isProtected == b.isProtected && a.secret == b.secret && a.attributes == b.attributes && a.children.size() == b.children.size()
        && std::equal(a.children.cbegin(), a.children.cend(), b.children.cbegin(), [](const auto &one, const auto &other) { return same(*one, *other); });
}

// The key ----------------------------------------------------------------------------------------

namespace {

// More memory or more work than another function. One that was made otherwise is not compared: it does.
bool asksMore(const Kdf &kdf, const Kdf &than)
{
    return (kdf.kind == Kdf::Aes) != (than.kind == Kdf::Aes) || kdf.memory > than.memory || kdf.memory * kdf.passes > than.memory * than.passes;
}

} // namespace

bool readKdf(const QByteArray &bytes, Kdf *kdf, Error *error)
{
    QHash<QByteArray, QPair<quint8, QByteArray>> items;
    *error = Error::Damaged;
    if (!readDictionary(bytes, &items))
        return false;
    const auto number = [&items](const char *name, quint64 otherwise) {
        const auto [type, value] = items.value(name);
        if (type == UInt64 && value.size() == 8)
            return qFromLittleEndian<quint64>(value.constData());
        return type == UInt32 && value.size() == 4 ? quint64(qFromLittleEndian<quint32>(value.constData())) : otherwise;
    };
    const QByteArray id = items.value("$UUID").second;
    kdf->salt = items.value("S").second;
    if (id == kAesKdf || id == kAesKdf4) {
        kdf->kind = Kdf::Aes;
        kdf->passes = number("R", 0);
        if (kdf->salt.size() != 32)
            return false;
        *error = kdf->passes > kMaxRounds ? Error::TooHeavy : Error::None;
        return *error == Error::None;
    }
    if (id != kArgon2d && id != kArgon2id) {
        *error = Error::Unsupported;
        return false;
    }
    kdf->kind = id == kArgon2d ? Kdf::Argon2d : Kdf::Argon2id;
    kdf->version = quint32(number("V", 0));
    kdf->lanes = quint32(std::min<quint64>(number("P", 0), 0xffffffff));
    kdf->memory = number("M", 0);
    kdf->passes = number("I", 0);
    kdf->secret = items.value("K").second;
    kdf->data = items.value("A").second;
    if ((kdf->version != 0x10 && kdf->version != 0x13) || kdf->lanes < 1 || kdf->passes < 1 || kdf->salt.size() < 8 || kdf->salt.size() > 1024 || kdf->memory < 8 * 1024 * quint64(kdf->lanes)
        || kdf->secret.size() > 1024 || kdf->data.size() > 1024)
        return false;
    *error = kdf->memory > kMaxMemory || kdf->passes > kMaxWork / kdf->memory || kdf->lanes > kMaxLanes ? Error::TooHeavy : Error::None;
    return *error == Error::None;
}

QByteArray writeKdf(const Kdf &kdf)
{
    QByteArray out = little(quint16(0x0100));
    writeItem(&out, ByteArray, "$UUID", kdf.kind == Kdf::Aes ? kAesKdf4 : kdf.kind == Kdf::Argon2d ? kArgon2d : kArgon2id);
    if (kdf.kind == Kdf::Aes) {
        writeItem(&out, UInt64, "R", little(kdf.passes));
        writeItem(&out, ByteArray, "S", kdf.salt);
    } else {
        writeItem(&out, UInt32, "V", little(kdf.version));
        writeItem(&out, UInt64, "I", little(kdf.passes));
        writeItem(&out, UInt64, "M", little(kdf.memory));
        writeItem(&out, UInt32, "P", little(kdf.lanes));
        writeItem(&out, ByteArray, "S", kdf.salt);
    }
    return out + '\0';
}

QByteArray makeKey(const Kdf &kdf, const QByteArray &password)
{
    // One part, the password: a file that also has a key file does not open here.
    Clean first{sha256(password)}, composite{sha256(first.bytes)};
    QByteArray out(32, '\0');
    if (kdf.kind == Kdf::Aes) {
        // Each half encrypted by itself `passes` times: what CBC does to zeros, begun with the half.
        const QByteArray zeros(1024 * 1024, '\0');
        Clean piece{QByteArray(zeros.size() + 16, '\0')};
        for (int half = 0; half < 2; ++half) {
            Clean at{composite.bytes.mid(16 * half, 16)};
            EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
            bool ok = EVP_EncryptInit_ex(context, EVP_aes_256_cbc(), nullptr, reinterpret_cast<const unsigned char *>(kdf.salt.constData()),
                                         reinterpret_cast<const unsigned char *>(at.bytes.constData()))
                == 1;
            EVP_CIPHER_CTX_set_padding(context, 0);
            for (quint64 left = kdf.passes * 16; ok && left > 0;) {
                const int size = int(std::min<quint64>(left, quint64(zeros.size())));
                int made = 0;
                ok = EVP_EncryptUpdate(context, reinterpret_cast<unsigned char *>(piece.bytes.data()), &made, reinterpret_cast<const unsigned char *>(zeros.constData()), size) == 1 && made == size;
                std::memcpy(at.bytes.data(), piece.bytes.constData() + size - 16, 16);
                left -= quint64(size);
            }
            EVP_CIPHER_CTX_free(context);
            if (!ok)
                return {};
            std::memcpy(out.data() + 16 * half, at.bytes.constData(), 16);
        }
        Clean both{out};
        return sha256(both.bytes);
    }
    EVP_KDF *kind = EVP_KDF_fetch(nullptr, kdf.kind == Kdf::Argon2d ? "ARGON2D" : "ARGON2ID", nullptr);
    if (!kind)
        return {};
    EVP_KDF_CTX *context = EVP_KDF_CTX_new(kind);
    quint32 passes = quint32(kdf.passes), lanes = kdf.lanes, memory = quint32(kdf.memory / 1024), version = kdf.version;
    const auto bytes = [](const char *name, const QByteArray &value) { return OSSL_PARAM_construct_octet_string(name, const_cast<char *>(value.constData()), size_t(value.size())); };
    std::vector<OSSL_PARAM> params{bytes(OSSL_KDF_PARAM_PASSWORD, composite.bytes), bytes(OSSL_KDF_PARAM_SALT, kdf.salt), OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ITER, &passes),
                                   OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_LANES, &lanes), OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &memory),
                                   OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_VERSION, &version)};
    if (!kdf.secret.isEmpty())
        params.push_back(bytes(OSSL_KDF_PARAM_SECRET, kdf.secret));
    if (!kdf.data.isEmpty())
        params.push_back(bytes(OSSL_KDF_PARAM_ARGON2_AD, kdf.data));
    params.push_back(OSSL_PARAM_construct_end());
    const bool ok = context && EVP_KDF_derive(context, reinterpret_cast<unsigned char *>(out.data()), size_t(out.size()), params.data()) == 1;
    EVP_KDF_CTX_free(context);
    EVP_KDF_free(kind);
    return ok ? out : QByteArray();
}

// The file ---------------------------------------------------------------------------------------

File::~File()
{
    clean(m_key);
}

std::unique_ptr<File> File::read(const QByteArray &bytes, const QByteArray &password, Error *error, const File *keys)
{
    *error = Error::NotKdbx;
    if (bytes.size() > kMaxFile) {
        *error = Error::TooBig;
        return nullptr;
    }
    Bytes in(bytes);
    quint32 first = 0, second = 0, version = 0;
    if (!in.number(&first) || !in.number(&second) || first != kSignature1 || (second != kSignature2 && second != kOldSignature2) || !in.number(&version))
        return nullptr;
    if (second == kOldSignature2 || (version >> 16) != kMajor) {
        *error = second == kOldSignature2 || (version >> 16) < kMajor ? Error::Older : Error::Unsupported;
        return nullptr;
    }
    std::unique_ptr<File> file(new File);
    file->m_version = version;
    // A later minor version may hold something that has no place here.
    file->m_readOnly = (version & 0xffff) > kMinor;
    *error = Error::Damaged;
    QByteArray seed, iv;
    quint32 compression = 0;
    for (bool end = false; !end;) {
        quint8 type = 0;
        quint32 size = 0;
        QByteArray value;
        if (!in.number(&type) || !in.number(&size) || size > kMaxHeaderField || !in.take(size, &value) || file->m_others.size() > 64)
            return nullptr;
        switch (type) {
        case Field::End:
            end = true;
            break;
        case Field::Cipher:
            file->m_cipher = value;
            break;
        case Field::Compression:
            if (value.size() != 4)
                return nullptr;
            compression = qFromLittleEndian<quint32>(value.constData());
            break;
        case Field::MasterSeed:
            seed = value;
            break;
        case Field::Iv:
            iv = value;
            break;
        case Field::KdfParameters:
            file->m_kdf = value;
            break;
        case 1: // a comment
        case 12: // what plugins keep in the open
            file->m_others.append({type, value});
            break;
        default:
            file->m_others.append({type, value});
            file->m_readOnly = true;
        }
    }
    const QByteArray header = bytes.left(in.at());
    QByteArray digest, code;
    if (!in.take(32, &digest) || !in.take(32, &code) || !equal(digest, sha256(header)) || seed.size() != 32)
        return nullptr;
    file->m_gzip = compression == 1;
    if ((file->m_cipher != kAes && file->m_cipher != kChaCha) || compression > 1) {
        *error = Error::Unsupported;
        return nullptr;
    }
    Kdf kdf;
    if (!readKdf(file->m_kdf, &kdf, error))
        return nullptr;
    const bool made = keys && keys->m_kdf == file->m_kdf;
    if (Kdf known; keys && !made && (!readKdf(keys->m_kdf, &known, error) || asksMore(kdf, known))) {
        *error = Error::TooHeavy;
        return nullptr;
    }
    file->m_key = made ? QByteArray(keys->m_key.constData(), keys->m_key.size()) : makeKey(kdf, password);
    if (file->m_key.isEmpty()) {
        *error = Error::TooHeavy;
        return nullptr;
    }
    // The code of the header, then the one of each block: nothing is decrypted before, and nothing is parsed.
    Clean base{sha512(seed, file->m_key, QByteArray(1, '\1'))};
    if (!equal(code, codeOf(~0ull, base.bytes, header))) {
        *error = Error::Password;
        return nullptr;
    }
    *error = Error::Damaged;
    QByteArray hidden;
    hidden.reserve(in.left());
    for (quint64 index = 0;; ++index) {
        quint32 size = 0;
        QByteArray block;
        if (!in.take(32, &code) || !in.number(&size) || !in.take(size, &block) || !equal(code, codeOf(index, base.bytes, little(index) + little(size) + block)))
            return nullptr;
        if (size == 0)
            break;
        hidden += block;
    }
    bool ok = false;
    Clean key{sha256(seed, file->m_key)}, inner{body(file->m_cipher, key.bytes, iv, hidden, false, &ok)};
    if (!ok)
        return nullptr;
    if (file->m_gzip) {
        QByteArray whole = gunzip(inner.bytes, error);
        clean(inner.bytes);
        inner.bytes = whole;
        if (*error != Error::None)
            return nullptr;
    }
    return file->parse(inner.bytes, error) ? std::move(file) : nullptr;
}

bool File::parse(const QByteArray &bytes, Error *error)
{
    *error = Error::Damaged;
    Bytes in(bytes);
    quint32 id = 0;
    Clean key;
    for (bool end = false; !end;) {
        quint8 type = 0;
        quint32 size = 0;
        QByteArray value;
        if (!in.number(&type) || !in.number(&size) || !in.take(size, &value) || binaries.size() > 100000)
            return false;
        switch (type) {
        case InnerEnd:
            end = true;
            break;
        case StreamId:
            if (value.size() != 4)
                return false;
            id = qFromLittleEndian<quint32>(value.constData());
            break;
        case StreamKey:
            key.bytes = value;
            break;
        case InnerBinary:
            if (value.isEmpty())
                return false;
            binaries.push_back({quint8(value.at(0)), value.mid(1)});
            break;
        default:
            m_readOnly = true;
        }
    }
    if (id != kSalsa20 && id != kChaCha20) {
        *error = Error::Unsupported;
        return false;
    }
    if (in.left() > kMaxXml) {
        *error = Error::TooBig;
        return false;
    }
    Stream stream(id, key.bytes);
    bool known = true;
    // (no copy: the document is where it was unpacked)
    root = readXml(QByteArray::fromRawData(bytes.constData() + in.at(), in.left()), stream, &known, error);
    m_readOnly = m_readOnly || !known;
    if (!root)
        return false;
    // Every file has its first group, even one without an entry: without it this is no whole file.
    const Node *content = root->child(QLatin1StringView("Root"));
    *error = content && content->child(QLatin1StringView("Group")) ? Error::None : Error::Damaged;
    return *error == Error::None;
}

std::unique_ptr<File> File::make(const QByteArray &password, const QString &name, const Kdf &wanted, qint64 seconds)
{
    Kdf kdf = wanted;
    if (kdf.salt.isEmpty())
        kdf.salt = random(32);
    std::unique_ptr<File> file(new File);
    file->m_cipher = kAes;
    file->m_kdf = writeKdf(kdf);
    file->m_key = kdf.salt.isEmpty() ? QByteArray() : makeKey(kdf, password);
    if (file->m_key.isEmpty())
        return nullptr;
    file->root = std::make_unique<Node>(QStringLiteral("KeePassFile"));
    const QString now = writeDate(seconds > 0 ? seconds : QDateTime::currentSecsSinceEpoch()), id = QString::fromLatin1(random(16).toBase64());
    Node *meta = file->root->add(QStringLiteral("Meta"));
    for (const auto &[key, value] : std::initializer_list<QPair<const char *, QString>>{
             {"Generator", QStringLiteral("Grassfield")}, {"DatabaseName", name}, {"DatabaseNameChanged", now}, {"DatabaseDescription", {}}, {"DatabaseDescriptionChanged", now}, {"DefaultUserName", {}},
             {"DefaultUserNameChanged", now}, {"MaintenanceHistoryDays", QStringLiteral("365")}, {"Color", {}}, {"MasterKeyChanged", now}, {"MasterKeyChangeRec", QStringLiteral("-1")},
             {"MasterKeyChangeForce", QStringLiteral("-1")}})
        meta->add(QString::fromLatin1(key), value);
    Node *protection = meta->add(QStringLiteral("MemoryProtection"));
    for (const char *key : {"ProtectTitle", "ProtectUserName", "ProtectPassword", "ProtectURL", "ProtectNotes"})
        protection->add(QString::fromLatin1(key), std::strcmp(key, "ProtectPassword") == 0 ? QStringLiteral("True") : QStringLiteral("False"));
    const QString none = QString::fromLatin1(QByteArray(16, '\0').toBase64());
    for (const auto &[key, value] : std::initializer_list<QPair<const char *, QString>>{
             {"RecycleBinEnabled", QStringLiteral("True")}, {"RecycleBinUUID", none}, {"RecycleBinChanged", now}, {"EntryTemplatesGroup", none}, {"EntryTemplatesGroupChanged", now},
             {"LastSelectedGroup", none}, {"LastTopVisibleGroup", none}, {"HistoryMaxItems", QStringLiteral("10")}, {"HistoryMaxSize", QStringLiteral("6291456")}, {"SettingsChanged", now}})
        meta->add(QString::fromLatin1(key), value);
    Node *content = file->root->add(QStringLiteral("Root"));
    Node *group = content->add(QStringLiteral("Group"));
    group->add(QStringLiteral("UUID"), id);
    group->add(QStringLiteral("Name"), name);
    group->add(QStringLiteral("Notes"));
    group->add(QStringLiteral("IconID"), QStringLiteral("48"));
    Node *times = group->add(QStringLiteral("Times"));
    for (const char *key : {"LastModificationTime", "CreationTime", "LastAccessTime", "ExpiryTime", "LocationChanged"})
        times->add(QString::fromLatin1(key), now);
    times->add(QStringLiteral("Expires"), QStringLiteral("False"));
    times->add(QStringLiteral("UsageCount"), QStringLiteral("0"));
    group->add(QStringLiteral("IsExpanded"), QStringLiteral("True"));
    group->add(QStringLiteral("DefaultAutoTypeSequence"));
    group->add(QStringLiteral("EnableAutoType"), QStringLiteral("null"));
    group->add(QStringLiteral("EnableSearching"), QStringLiteral("null"));
    group->add(QStringLiteral("LastTopVisibleEntry"), none);
    content->add(QStringLiteral("DeletedObjects"));
    return id.isEmpty() ? nullptr : std::move(file);
}

QByteArray File::write() const
{
    const QByteArray seed = random(32), iv = random(m_cipher == kAes ? 16 : 12);
    Clean streamKey{random(64)};
    if (seed.isEmpty() || iv.isEmpty() || streamKey.bytes.isEmpty() || m_readOnly)
        return {};
    const auto field = [](QByteArray *out, quint8 type, const QByteArray &value) { *out += char(type) + little(quint32(value.size())) + value; };
    QByteArray header = little(kSignature1) + little(kSignature2) + little(m_version);
    field(&header, Field::Cipher, m_cipher);
    field(&header, Field::Compression, little(quint32(m_gzip ? 1 : 0)));
    field(&header, Field::MasterSeed, seed);
    field(&header, Field::Iv, iv);
    field(&header, Field::KdfParameters, m_kdf);
    for (const auto &[type, value] : m_others)
        field(&header, type, value);
    field(&header, Field::End, "\r\n\r\n");

    Clean inner;
    field(&inner.bytes, StreamId, little(kChaCha20));
    field(&inner.bytes, StreamKey, streamKey.bytes);
    for (const Binary &one : binaries)
        field(&inner.bytes, InnerBinary, char(one.flags) + one.data);
    field(&inner.bytes, InnerEnd, {});
    inner.bytes += "<?xml version=\"1.0\" encoding=\"utf-8\" standalone=\"yes\"?>\n";
    {
        Stream stream(kChaCha20, streamKey.bytes);
        writeXml(*root, stream, &inner.bytes);
    }
    // What another device would read is what was meant, whatever it holds.
    {
        std::unique_ptr<File> again(new File);
        Error error = Error::None;
        const bool parsed = again->parse(inner.bytes, &error);
        const auto alike = [](const Binary &a, const Binary &b) { return a.flags == b.flags && a.data == b.data; };
        if (!parsed || again->m_readOnly || !same(*root, *again->root) || !std::equal(binaries.cbegin(), binaries.cend(), again->binaries.cbegin(), again->binaries.cend(), alike))
            return {};
    }
    Clean packed{m_gzip ? gzip(inner.bytes) : QByteArray(inner.bytes.constData(), inner.bytes.size())};
    if (packed.bytes.isEmpty())
        return {};
    bool ok = false;
    Clean key{sha256(seed, m_key)}, base{sha512(seed, m_key, QByteArray(1, '\1'))};
    const QByteArray hidden = body(m_cipher, key.bytes, iv, packed.bytes, true, &ok);
    if (!ok)
        return {};
    QByteArray out = header + sha256(header) + codeOf(~0ull, base.bytes, header);
    constexpr qsizetype kBlock = 1024 * 1024;
    quint64 index = 0;
    for (qsizetype at = 0;; at += kBlock, ++index) {
        const QByteArray block = hidden.mid(at, kBlock), size = little(quint32(block.size()));
        out += codeOf(index, base.bytes, little(index) + size + block) + size + block;
        if (block.isEmpty())
            break;
    }
    return out;
}

// The dates --------------------------------------------------------------------------------------

namespace {
constexpr qint64 kYearOne = 62135596800; // from the first of January of the year 1 to 1970
}

qint64 readDate(const QString &text)
{
    const QByteArray bytes = QByteArray::fromBase64(text.trimmed().toLatin1());
    if (text.contains(QLatin1Char('-')) || bytes.size() != 8) {
        const QDateTime date = QDateTime::fromString(text.trimmed(), Qt::ISODate);
        return date.isValid() ? std::max<qint64>(0, date.toSecsSinceEpoch()) : 0;
    }
    const qint64 seconds = qFromLittleEndian<qint64>(bytes.constData());
    // (up to the year 9999, as the programs that write it)
    return seconds > kYearOne && seconds < 315537897600 ? seconds - kYearOne : 0;
}

QString writeDate(qint64 seconds)
{
    return QString::fromLatin1(little(seconds + kYearOne).toBase64());
}

} // namespace passwords::kdbx
