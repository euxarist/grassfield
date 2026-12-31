#include "otpmigration.h"

#include "otp.h"

#include <QHash>
#include <QUrl>
#include <QUrlQuery>

#include <optional>

namespace passwords {

namespace {

constexpr QLatin1String kStart("otpauth-migration://");

// One field of a message (protobuf): its number, and its value or its bytes.
struct Field
{
    quint64 number = 0;
    quint64 value = 0;
    QByteArrayView bytes;
};

std::optional<quint64> numberIn(QByteArrayView &in)
{
    quint64 out = 0;
    for (int at = 0; at < 10 && at < in.size(); ++at) {
        const auto byte = quint8(in.at(at));
        out |= at < 9 ? quint64(byte & 0x7f) << (7 * at) : quint64(byte & 1) << 63;
        if (!(byte & 0x80)) {
            in = in.sliced(at + 1);
            return out;
        }
    }
    return {};
}

// The next one; nothing when it is cut or is no field.
std::optional<Field> fieldIn(QByteArrayView &in)
{
    const auto start = numberIn(in);
    if (!start || *start >> 3 == 0)
        return {};
    Field out{*start >> 3, 0, {}};
    quint64 size = 0;
    switch (*start & 7) {
    case 0: {
        const auto value = numberIn(in);
        if (!value)
            return {};
        out.value = *value;
        return out;
    }
    case 1:
        size = 8;
        break;
    case 2: {
        const auto length = numberIn(in);
        if (!length)
            return {};
        size = *length;
        break;
    }
    case 5:
        size = 4;
        break;
    default:
        return {};
    }
    if (size > quint64(in.size()))
        return {};
    out.bytes = in.first(qsizetype(size));
    in = in.sliced(qsizetype(size));
    return out;
}

// One account. False: it is cut. `why` is empty when its code can be kept.
bool accountIn(QByteArrayView in, Otp *out, QString *why)
{
    QString name;
    quint64 algorithm = 0, digits = 0, type = 0;
    while (!in.isEmpty()) {
        const auto field = fieldIn(in);
        if (!field)
            return false;
        switch (field->number) {
        case 1:
            wipe(out->key);
            out->key = field->bytes.toByteArray();
            break;
        case 2:
            name = QString::fromUtf8(field->bytes);
            break;
        case 3:
            out->issuer = QString::fromUtf8(field->bytes);
            break;
        case 4:
            algorithm = field->value;
            break;
        case 5:
            digits = field->value;
            break;
        case 6:
            type = field->value;
            break;
        }
    }
    // "Site:account", as in the address of one code.
    const int colon = int(name.indexOf(QLatin1Char(':')));
    if (out->issuer.isEmpty())
        out->issuer = name.left(std::max(0, colon));
    out->issuer = otpName(out->issuer);
    out->account = otpName(name.mid(colon + 1));
    // 0: not said. 4 is MD5, that no site asks for and that is not kept here.
    constexpr QCryptographicHash::Algorithm kAlgorithms[] = {QCryptographicHash::Sha1, QCryptographicHash::Sha1, QCryptographicHash::Sha256, QCryptographicHash::Sha512};
    const bool known = algorithm < std::size(kAlgorithms) && digits <= 2;
    if (known) {
        out->algorithm = kAlgorithms[algorithm];
        out->digits = digits == 2 ? 8 : 6;
    }
    // (2: with time; 1: counted)
    if (!known || type != 2 || checkOtp(*out) != OtpError::None)
        *why = QStringLiteral("code");
    return true;
}

} // namespace

bool isMigration(const QString &text)
{
    return text.trimmed().startsWith(kStart, Qt::CaseInsensitive);
}

Migration readMigration(const QString &text)
{
    Migration out;
    const auto refused = [&out] {
        wipe(out.found.logins);
        out = Migration();
        out.found.error = QStringLiteral("text");
        return out;
    };
    const QString typed = text.trimmed();
    if (!isMigration(typed) || typed.size() > kMaxOtpText)
        return refused();
    const QUrl url(typed);
    QString data = QUrlQuery(url).queryItemValue(QStringLiteral("data"), QUrl::FullyDecoded);
    // (some readers of QR codes take the plus of the address for a space)
    data.replace(QLatin1Char(' '), QLatin1Char('+'));
    QByteArray letters = data.toLatin1();
    wipe(data);
    auto decoded = QByteArray::fromBase64Encoding(letters, QByteArray::AbortOnBase64DecodingErrors);
    wipe(letters);
    if (!url.isValid() || url.host() != QLatin1String("offline") || !decoded || decoded.decoded.isEmpty()) {
        wipe(decoded.decoded);
        return refused();
    }
    QByteArrayView in(decoded.decoded);
    QHash<QPair<QString, QString>, qsizetype> seen; // where it is in out.found.logins
    quint64 parts = 1, part = 0;
    bool whole = true;
    while (whole && !in.isEmpty()) {
        const auto field = fieldIn(in);
        whole = field.has_value() && (field->number != 1 || out.found.logins.size() + out.found.skipped.size() < kMaxMigration);
        if (whole && field->number == 1) {
            Otp otp;
            QString why;
            whole = accountIn(field->bytes, &otp, &why);
            const QPair<QString, QString> names{otp.issuer, otp.account};
            if (whole && why.isEmpty() && names == QPair<QString, QString>())
                why = QStringLiteral("code");
            else if (const auto first = seen.constFind(names); whole && why.isEmpty() && first != seen.cend())
                why = sameCodes(out.found.logins.at(*first).code, otp) ? QStringLiteral("twice") : QStringLiteral("otherKey");
            const QString address = whole && why.isEmpty() ? otpAddress(otp) : QString();
            if (!address.isEmpty()) {
                seen.insert(names, out.found.logins.size());
                out.found.logins.append(Login{{}, otp.account, {}, address, false, otp.issuer, false});
            } else if (whole) {
                out.found.skipped.append({otp.issuer, otp.account, why.isEmpty() ? QStringLiteral("code") : why, false, why != QLatin1String("twice")});
            }
            wipe(otp);
        } else if (whole && field->number == 3) {
            parts = field->value;
        } else if (whole && field->number == 4) {
            part = field->value;
        }
    }
    wipe(decoded.decoded);
    if (!whole || (out.found.logins.isEmpty() && out.found.skipped.isEmpty()))
        return refused();
    if (parts > 1 && parts <= kMaxMigration && part < parts) {
        out.parts = int(parts);
        out.part = int(part) + 1;
    }
    return out;
}

} // namespace passwords
