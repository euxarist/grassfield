// The codes that a site asks for after the password (docs/specs/passwords.md section "One-time codes"; ADR-0125): TOTP, RFC 6238. What is kept is one text, an
// otpauth:// address in one form; what comes in is typed, pasted, or read in a QR code or a file, and is untrusted.
#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QString>

namespace passwords {

struct Otp
{
    QByteArray key;
    // What the site calls itself and the account. Empty when it did not say.
    QString issuer;
    QString account;
    QCryptographicHash::Algorithm algorithm = QCryptographicHash::Sha1;
    int digits = 6;
    int period = 30; // seconds
};

// Why a text gives no codes.
enum class OtpError {
    None,
    Empty,
    Key, // letters or digits that no key has
    Short,
    Long,
    Counter, // HOTP: a code for each use, counted
    Kind, // another kind of address
    Algorithm,
    Digits,
    Period,
};

// Under it, what was typed is a password or a word: the shortest keys that sites give have sixteen characters.
constexpr int kMinOtpKey = 10;
constexpr int kMaxOtpKey = 128;
constexpr int kMaxOtpName = 256;
// What is read is bounded, and so is what is kept: the longest address that otpAddress() makes has to be under it, or it would never be read again. Its names are
// there three times (the site's twice), nine letters for each of theirs at most (three bytes, written %E5); a key takes eight letters for five bytes.
constexpr int kMaxOtpText = 8192;
static_assert(3 * 9 * kMaxOtpName + kMaxOtpKey * 8 / 5 + 256 <= kMaxOtpText);
constexpr int kMinOtpPeriod = 10;
constexpr int kMaxOtpPeriod = 300;

// A key as a site writes it (spaces, dashes, small letters, with or without its padding), or an otpauth:// address. `out` is whole when the answer is None.
OtpError readOtp(const QString &text, Otp *out);
// The same bounds, for one that was read otherwise.
OtpError checkOtp(const Otp &otp);
// The one form that is kept: what is not said has its usual value (SHA-1, six digits, 30 s). It is read back before it is given: "" when it would not make the same codes.
QString otpAddress(const Otp &otp);
// The codes of this address are these, at every moment, whatever the names.
bool sameCodes(const QString &address, const Otp &otp);
// The key to type elsewhere, in groups of four.
QString otpKeyText(const Otp &otp);

// The code at this moment (seconds since 1970), and how long it still is the one.
QString otpCode(const Otp &otp, qint64 seconds);
int otpLeft(const Otp &otp, qint64 seconds);

// A name from elsewhere, as it can be kept and read: one line, bounded, in the order it is written.
QString otpName(const QString &text);

void wipe(Otp &otp);

} // namespace passwords
