#include "otp.h"

#include "passwordlogic.h"

#include <QMessageAuthenticationCode>
#include <QUrl>
#include <QUrlQuery>
#include <QtEndian>

#include <algorithm>

namespace passwords {

namespace {
constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"; // RFC 4648 section 6

struct Hash
{
    QCryptographicHash::Algorithm algorithm;
    const char *name;
};
constexpr Hash kHashes[] = {{QCryptographicHash::Sha1, "SHA1"}, {QCryptographicHash::Sha256, "SHA256"}, {QCryptographicHash::Sha512, "SHA512"}};

OtpError readKey(const QString &text, QByteArray *key)
{
    quint32 bits = 0;
    int held = 0;
    bool any = false;
    for (const QChar c : text) {
        // (a page may put any space between the groups)
        if (c.isSpace() || c == QLatin1Char('-') || c == QLatin1Char('='))
            continue;
        const char16_t u = c.unicode();
        const int value = u >= 'A' && u <= 'Z' ? u - 'A' : u >= 'a' && u <= 'z' ? u - 'a' : u >= '2' && u <= '7' ? u - '2' + 26 : -1;
        if (value < 0)
            return OtpError::Key;
        any = true;
        bits = (bits << 5 | quint32(value)) & 0xfff;
        held += 5;
        if (held >= 8) {
            held -= 8;
            key->append(char(bits >> held & 0xff));
        }
        if (key->size() > kMaxOtpKey)
            return OtpError::Long;
    }
    // (the bits that are left over are none of the key: every reader of keys lets them go)
    return !any ? OtpError::Empty : OtpError::None;
}

QString keyText(const QByteArray &key)
{
    QString out;
    quint32 bits = 0;
    int held = 0;
    for (const char c : key) {
        bits = (bits << 8 | quint8(c)) & 0xfff;
        for (held += 8; held >= 5; held -= 5)
            out.append(QLatin1Char(kAlphabet[bits >> (held - 5) & 31]));
    }
    if (held > 0)
        out.append(QLatin1Char(kAlphabet[bits << (5 - held) & 31]));
    return out;
}

// A number of the address: what is not there has its usual value; anything but a number is none that is allowed.
int numberOf(const QUrlQuery &query, const char *name, int usual)
{
    const QString text = query.queryItemValue(QLatin1String(name));
    bool ok = false;
    const int value = text.toInt(&ok);
    return text.isEmpty() ? usual : ok ? value : 0;
}

OtpError readAddress(const QString &text, Otp *out)
{
    const QUrl url(text);
    const QString kind = url.host().toLower();
    if (kind == QLatin1String("hotp"))
        return OtpError::Counter;
    if (!url.isValid() || kind != QLatin1String("totp"))
        return OtpError::Kind;
    const QUrlQuery query(url);
    // "Site:account", or the account alone.
    const QString label = url.path(QUrl::FullyDecoded).mid(1);
    const int colon = int(label.indexOf(QLatin1Char(':')));
    const QString issuer = query.queryItemValue(QStringLiteral("issuer"), QUrl::FullyDecoded);
    out->issuer = otpName(!issuer.isEmpty() ? issuer : label.left(std::max(0, colon)));
    out->account = otpName(label.mid(colon + 1));
    out->digits = numberOf(query, "digits", 6);
    out->period = numberOf(query, "period", 30);
    // "SHA256", and "SHA-256" or "HmacSHA256" as some write it.
    const QString given = query.queryItemValue(QStringLiteral("algorithm"));
    QString name = given.toUpper().remove(QLatin1Char('-'));
    if (name.startsWith(QLatin1String("HMAC")))
        name.remove(0, 4);
    const auto hash = std::find_if(std::begin(kHashes), std::end(kHashes), [&](const Hash &one) { return given.isEmpty() || name == QLatin1String(one.name); });
    if (hash == std::end(kHashes))
        return OtpError::Algorithm;
    out->algorithm = hash->algorithm;
    QString key = query.queryItemValue(QStringLiteral("secret"), QUrl::FullyDecoded);
    const OtpError error = readKey(key, &out->key);
    wipe(key);
    return error;
}
} // namespace

OtpError readOtp(const QString &text, Otp *out)
{
    *out = Otp();
    const QString typed = text.trimmed();
    if (typed.size() > kMaxOtpText)
        return OtpError::Long;
    const bool address = typed.contains(QLatin1String("://"));
    if (address && !typed.startsWith(QLatin1String("otpauth://"), Qt::CaseInsensitive))
        return OtpError::Kind;
    OtpError error = address ? readAddress(typed, out) : readKey(typed, &out->key);
    if (error == OtpError::None)
        error = checkOtp(*out);
    if (error != OtpError::None)
        wipe(*out);
    return error;
}

OtpError checkOtp(const Otp &otp)
{
    if (otp.key.isEmpty())
        return OtpError::Empty;
    if (otp.key.size() < kMinOtpKey)
        return OtpError::Short;
    if (otp.key.size() > kMaxOtpKey)
        return OtpError::Long;
    if (otp.digits < 6 || otp.digits > 8)
        return OtpError::Digits;
    if (otp.period < kMinOtpPeriod || otp.period > kMaxOtpPeriod)
        return OtpError::Period;
    return OtpError::None;
}

QString otpAddress(const Otp &otp)
{
    const auto escaped = [](const QString &text) { return QString::fromLatin1(QUrl::toPercentEncoding(text)); };
    QString out = QStringLiteral("otpauth://totp/");
    // (a colon parts the two names: one of the account's own is written %3A, as every character that means something in an address)
    if (!otp.issuer.isEmpty())
        out += escaped(otp.issuer) + QLatin1Char(':');
    out += escaped(otp.account) + QStringLiteral("?secret=");
    QString key = keyText(otp.key);
    out += key;
    wipe(key);
    if (!otp.issuer.isEmpty())
        out += QStringLiteral("&issuer=") + escaped(otp.issuer);
    if (otp.algorithm != QCryptographicHash::Sha1)
        out += QStringLiteral("&algorithm=") + (otp.algorithm == QCryptographicHash::Sha256 ? QStringLiteral("SHA256") : QStringLiteral("SHA512"));
    if (otp.digits != 6)
        out += QStringLiteral("&digits=%1").arg(otp.digits);
    if (otp.period != 30)
        out += QStringLiteral("&period=%1").arg(otp.period);
    if (!sameCodes(out, otp))
        wipe(out);
    return out;
}

bool sameCodes(const QString &address, const Otp &otp)
{
    Otp read;
    const bool same = readOtp(address, &read) == OtpError::None && read.key == otp.key && read.algorithm == otp.algorithm && read.digits == otp.digits && read.period == otp.period;
    wipe(read);
    return same;
}

QString otpKeyText(const Otp &otp)
{
    QString key = keyText(otp.key), out;
    for (int i = 0; i < key.size(); ++i) {
        if (i > 0 && i % 4 == 0)
            out.append(QLatin1Char(' '));
        out.append(key.at(i));
    }
    wipe(key);
    return out;
}

QString otpCode(const Otp &otp, qint64 seconds)
{
    if (checkOtp(otp) != OtpError::None)
        return {};
    uchar moving[8];
    qToBigEndian(quint64(std::max<qint64>(0, seconds) / otp.period), moving);
    const QByteArray mac = QMessageAuthenticationCode::hash(QByteArrayView(moving, 8), otp.key, otp.algorithm);
    // RFC 4226 section 5.3: four bytes from where the last one says.
    const quint32 bits = qFromBigEndian<quint32>(mac.constData() + (mac.back() & 0xf)) & 0x7fffffff;
    quint32 most = 1;
    for (int i = 0; i < otp.digits; ++i)
        most *= 10;
    return QString::number(bits % most).rightJustified(otp.digits, QLatin1Char('0'));
}

int otpLeft(const Otp &otp, qint64 seconds)
{
    return otp.period - int(std::max<qint64>(0, seconds) % otp.period);
}

QString otpName(const QString &text)
{
    QString out = text.left(4 * kMaxOtpName).removeIf([](QChar c) { return turnsText(c) || (c.category() == QChar::Other_Control && !c.isSpace()); }).simplified();
    out.truncate(kMaxOtpName);
    if (!out.isEmpty() && out.back().isHighSurrogate())
        out.chop(1);
    return out;
}

void wipe(Otp &otp)
{
    wipe(otp.key);
    otp = Otp();
}

} // namespace passwords
