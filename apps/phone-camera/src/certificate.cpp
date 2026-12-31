#include "certificate.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <memory>

#include <fcntl.h>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509v3.h>
#include <sys/stat.h>
#include <unistd.h>

namespace grassfield::phonecamera {

namespace {

// Phones refuse one that lasts longer than 398 days, whoever signed it.
constexpr long kDay = 24 * 60 * 60;
constexpr long kLasts = 397 * kDay;
constexpr int kRenewDays = 30;
constexpr int kKept = 12;
constexpr qint64 kFileBytes = 16 * 1024;

template <auto Free> struct Freed {
    template <typename T> void operator()(T *t) const { Free(t); }
};
using Key = std::unique_ptr<EVP_PKEY, Freed<EVP_PKEY_free>>;
using Certificate = std::unique_ptr<X509, Freed<X509_free>>;
using Memory = std::unique_ptr<BIO, Freed<BIO_free_all>>;
using Extension = std::unique_ptr<X509_EXTENSION, Freed<X509_EXTENSION_free>>;

QByteArray textOf(BIO *bio)
{
    char *data = nullptr;
    const long size = BIO_get_mem_data(bio, &data);
    return size > 0 ? QByteArray(data, size) : QByteArray();
}

bool extend(X509 *x, X509V3_CTX *context, int what, const QByteArray &value)
{
    const Extension e(X509V3_EXT_conf_nid(nullptr, context, what, value.constData()));
    return e && X509_add_ext(x, e.get(), -1) == 1;
}

// The certificate and its key in PEM; empty when OpenSSL refused.
QByteArray made(const QByteArray &address)
{
    const Key key(EVP_EC_gen("P-256"));
    const Certificate x(X509_new());
    unsigned char serial[16];
    if (!key || !x || RAND_bytes(serial, sizeof serial) != 1)
        return {};
    serial[0] = (serial[0] & 0x7f) | 0x40; // positive, and never short
    if (BIGNUM *number = BN_bin2bn(serial, sizeof serial, nullptr)) {
        BN_to_ASN1_INTEGER(number, X509_get_serialNumber(x.get()));
        BN_free(number);
    }
    X509_set_version(x.get(), X509_VERSION_3);
    // From yesterday: a phone's clock may be a little late.
    X509_gmtime_adj(X509_getm_notBefore(x.get()), -kDay);
    X509_gmtime_adj(X509_getm_notAfter(x.get()), kLasts - kDay);
    X509_set_pubkey(x.get(), key.get());
    // Anyone on the network may read it while the program runs: it says the address that they already speak with, and nothing else.
    X509_NAME *name = X509_NAME_new();
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>(address.constData()), int(address.size()), -1, 0);
    X509_set_subject_name(x.get(), name);
    X509_set_issuer_name(x.get(), name);
    X509_NAME_free(name);

    X509V3_CTX context;
    X509V3_set_ctx_nodb(&context);
    X509V3_set_ctx(&context, x.get(), x.get(), nullptr, nullptr, 0);
    if (!extend(x.get(), &context, NID_basic_constraints, "critical,CA:FALSE") || !extend(x.get(), &context, NID_key_usage, "critical,digitalSignature")
        || !extend(x.get(), &context, NID_ext_key_usage, "serverAuth") || !extend(x.get(), &context, NID_subject_alt_name, "IP:" + address)
        || X509_sign(x.get(), key.get(), EVP_sha256()) == 0)
        return {};

    const Memory out(BIO_new(BIO_s_mem()));
    if (!out || PEM_write_bio_X509(out.get(), x.get()) != 1 || PEM_write_bio_PrivateKey(out.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) != 1)
        return {};
    return textOf(out.get());
}

// A file of the person's alone, or nothing: one that others may read, a link or another person's is not ours.
QByteArray kept(int folder, const char *name)
{
    const int fd = ::openat(folder, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    struct stat s {};
    if (fd < 0)
        return {};
    QFile file;
    if (::fstat(fd, &s) != 0 || !S_ISREG(s.st_mode) || s.st_uid != ::geteuid() || (s.st_mode & 077) != 0 || !file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    return file.read(kFileBytes);
}

bool keep(int folder, const char *name, const QByteArray &bytes)
{
    // Its own name first, then the place of the old one: never half of a file.
    const QByteArray fresh = QByteArray(name) + ".new";
    ::unlinkat(folder, fresh.constData(), 0);
    const int fd = ::openat(folder, fresh.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0)
        return false;
    const bool whole = ::write(fd, bytes.constData(), size_t(bytes.size())) == bytes.size() && ::fsync(fd) == 0;
    return ::close(fd) == 0 && whole && ::renameat(folder, fresh.constData(), folder, name) == 0;
}

std::optional<Identity> read(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return std::nullopt;
    Identity out{QSslCertificate(bytes, QSsl::Pem), QSslKey(bytes, QSsl::Ec, QSsl::Pem)};
    if (out.certificate.isNull() || out.key.isNull())
        return std::nullopt;
    const Memory c(BIO_new_mem_buf(bytes.constData(), int(bytes.size()))), k(BIO_new_mem_buf(bytes.constData(), int(bytes.size())));
    const Certificate x(PEM_read_bio_X509(c.get(), nullptr, nullptr, nullptr));
    const Key p(PEM_read_bio_PrivateKey(k.get(), nullptr, nullptr, nullptr));
    if (!x || !p || X509_check_private_key(x.get(), p.get()) != 1)
        return std::nullopt;
    return out;
}

// Those of the addresses that this computer had last stay: the others go.
void forget(const QString &path)
{
    const QFileInfoList all = QDir(path).entryInfoList({QStringLiteral("*.pem")}, QDir::Files | QDir::System | QDir::Hidden, QDir::Time);
    for (const QFileInfo &one : all.mid(kKept))
        QFile::remove(one.filePath());
}

} // namespace

std::optional<Identity> identity(const QString &path, const QHostAddress &address)
{
    const QByteArray name = QFile::encodeName(path);
    if (address.protocol() != QAbstractSocket::IPv4Protocol || (::mkdir(name.constData(), 0700) != 0 && errno != EEXIST))
        return std::nullopt;
    const int folder = ::open(name.constData(), O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_RDONLY);
    struct stat s {};
    if (folder < 0)
        return std::nullopt;
    std::optional<Identity> out;
    if (::fstat(folder, &s) == 0 && s.st_uid == ::geteuid() && ::fchmod(folder, 0700) == 0) {
        const QByteArray text = address.toString().toLatin1(), file = text + ".pem";
        out = read(kept(folder, file.constData()));
        const QDateTime now = QDateTime::currentDateTimeUtc();
        if (!out || out->certificate.effectiveDate() > now || out->certificate.expiryDate() < now.addDays(kRenewDays)) {
            const QByteArray bytes = made(text);
            out = !bytes.isEmpty() && keep(folder, file.constData(), bytes) ? read(bytes) : std::nullopt;
            forget(path);
        }
    }
    ::close(folder);
    return out;
}

QString shortFingerprint(const QSslCertificate &certificate)
{
    return QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).first(8).toHex(':').toUpper());
}

} // namespace grassfield::phonecamera
