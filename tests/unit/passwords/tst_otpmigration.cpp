// The export code of Google Authenticator (ADR-0125): the accounts it holds, what is left out, and everything that is no such code.
#include "otpmigration.h"

#include "fakevault.h"
#include "otp.h"

#include <QElapsedTimer>
#include <QUrl>
#include <gtest/gtest.h>
#include <random>

using namespace passwords;

namespace {
const QByteArray kKey = "12345678901234567890"; // the one of RFC 6238

QByteArray number(quint64 value)
{
    QByteArray out;
    do {
        out.append(char((value & 0x7f) | (value > 0x7f ? 0x80 : 0)));
        value >>= 7;
    } while (value > 0);
    return out;
}
QByteArray field(int at, quint64 value)
{
    return number(quint64(at) << 3) + number(value);
}
QByteArray field(int at, const QByteArray &bytes)
{
    return number(quint64(at) << 3 | 2) + number(quint64(bytes.size())) + bytes;
}
QByteArray account(const QByteArray &name, const QByteArray &issuer, const QByteArray &key = kKey, quint64 algorithm = 1, quint64 digits = 1, quint64 type = 2)
{
    return field(1, field(1, key) + field(2, name) + field(3, issuer) + field(4, algorithm) + field(5, digits) + field(6, type) + field(7, 0));
}
QString link(const QByteArray &message)
{
    return s("otpauth-migration://offline?data=") + QString::fromLatin1(QUrl::toPercentEncoding(QString::fromLatin1(message.toBase64())));
}
// "issuer | account | the address", and the reasons of the others.
QStringList codes(const Migration &from)
{
    QStringList out;
    for (const Login &login : from.found.logins) {
        EXPECT_TRUE(login.site.isEmpty() && login.password.isEmpty() && !login.otherCode);
        out.append(login.issuer + s(" | ") + login.user + s(" | ") + login.code);
    }
    return out;
}
QStringList skipped(const Migration &from)
{
    QStringList out;
    for (const auto &one : from.found.skipped)
        out.append(one.site + s(" | ") + one.user + s(" | ") + one.why);
    return out;
}
} // namespace

TEST(OtpMigration, TheAccountsOfACode)
{
    // One account, as the app writes it when nothing is unusual: an algorithm and a length that are not said.
    const Migration one = readMigration(s("otpauth-migration://offline?data=CjEKCkhlbGxvId6tvu8SGEV4YW1wbGU6YWxpY2VAZ29vZ2xlLmNvbRoHRXhhbXBsZTAC"));
    EXPECT_EQ(one.found.error, QString());
    EXPECT_EQ(codes(one), QStringList{s("Example | alice@google.com | otpauth://totp/Example:alice%40google.com?secret=JBSWY3DPEHPK3PXP&issuer=Example")});
    EXPECT_EQ(one.parts, 1);

    const QByteArray all = account("Mail:ana@example.org", "Mail") + account("Bank: ana", "") + account("ana", "Caf\xc3\xa9", kKey, 2, 2) + account("only a name", "", kKey, 3, 0) + field(2, 1) + field(3, 3) + field(4, 1) + field(5, 77);
    const Migration several = readMigration(s("  ") + link(all) + s("\n"));
    const QString key = s("?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ");
    EXPECT_EQ(codes(several), (QStringList{s("Mail | ana@example.org | otpauth://totp/Mail:ana%40example.org") + key + s("&issuer=Mail"), s("Bank | ana | otpauth://totp/Bank:ana") + key + s("&issuer=Bank"),
                                           s("Café | ana | otpauth://totp/Caf%C3%A9:ana") + key + s("&issuer=Caf%C3%A9&algorithm=SHA256&digits=8"), s(" | only a name | otpauth://totp/only%20a%20name") + key + s("&algorithm=SHA512")}));
    EXPECT_TRUE(skipped(several).isEmpty());
    EXPECT_EQ(several.part, 2);
    EXPECT_EQ(several.parts, 3);
    // Every address that comes out is one that readOtp takes.
    for (const Login &login : several.found.logins) {
        Otp otp;
        EXPECT_EQ(readOtp(login.code, &otp), OtpError::None);
        EXPECT_EQ(otp.key, kKey);
    }
    // A plus that a reader took for a space, and one that the address does not escape.
    const QByteArray plus = account("ana", "Plus", "\xef\xbe" + QByteArray("\xfb\xef\xbe").repeated(5));
    ASSERT_TRUE(plus.toBase64().contains('+'));
    const QString bare = s("otpauth-migration://offline?data=") + QString::fromLatin1(plus.toBase64());
    EXPECT_EQ(codes(readMigration(bare)), codes(readMigration(link(plus))));
    EXPECT_EQ(codes(readMigration(QString(bare).replace(QLatin1Char('+'), QLatin1Char(' ')))), codes(readMigration(bare)));
    EXPECT_EQ(readMigration(bare).found.logins.size(), 1);
}

TEST(OtpMigration, WhatCannotBeKept)
{
    const Migration from = readMigration(link(account("counted", "A", kKey, 1, 1, 1) + account("md5", "A", kKey, 4) + account("later", "A", kKey, 9) + account("digits", "A", kKey, 1, 7) + account("short", "A", "12345") + account("none", "A", "")
                                              + account("kind", "A", kKey, 1, 1, 0) + account("", "") + account("kept", "A") + account("kept", "A", "another key of 20 byt") + account("long", "A", QByteArray(kMaxOtpKey + 1, 'k'))));
    EXPECT_EQ(from.found.error, QString());
    EXPECT_EQ(codes(from), QStringList{s("A | kept | otpauth://totp/A:kept?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&issuer=A")});
    EXPECT_EQ(skipped(from), (QStringList{s("A | counted | code"), s("A | md5 | code"), s("A | later | code"), s("A | digits | code"), s("A | short | code"), s("A | none | code"), s("A | kind | code"), s(" |  | code"),
                                          s("A | kept | otherKey"), s("A | long | code")}));
    // The same key again, and the same with codes of another length.
    EXPECT_EQ(skipped(readMigration(link(account("ana", "A") + account("ana", "A") + account("ana", "A", kKey, 1, 2)))), (QStringList{s("A | ana | twice"), s("A | ana | otherKey")}));
    // Names that would turn a line around or be many lines.
    const Migration names = readMigration(link(account("a\xe2\x80\xae" "b\n\nc", QByteArray(2000, 'x'))));
    ASSERT_EQ(names.found.logins.size(), 1);
    EXPECT_EQ(names.found.logins.at(0).user, s("ab c"));
    EXPECT_EQ(names.found.logins.at(0).issuer.size(), kMaxOtpName);
}

TEST(OtpMigration, WhatIsNone)
{
    const QByteArray one = account("ana", "A");
    EXPECT_TRUE(isMigration(link(one)));
    EXPECT_TRUE(isMigration(s(" OTPAUTH-MIGRATION://offline?data=")));
    for (const char *text : {"", "otpauth://totp/A?secret=GEZDGNBVGY3TQOJQ", "GEZDGNBVGY3TQOJQ", "otpauth-migration", "https://example.org/otpauth-migration://"})
        EXPECT_FALSE(isMigration(s(text))) << text;
    const QByteArray reasons[] = {
        {}, // nothing
        field(2, 1), // no account
        one.chopped(1), // cut
        one + "\x0a", // cut in the next one
        field(1, QByteArray("\x0a\xff\xff\xff\xff\xff\xff\xff\xff\x7f", 10)), // a length that is longer than the whole
        field(1, QByteArray("\x0a\x05" "ab", 4)),
        field(1, QByteArray(20, '\xff')), // a number without an end
        one + QByteArray("\x0b", 1), // a group
        one + QByteArray("\x02\x00", 2), // the field 0
        field(1, QByteArray()).repeated(kMaxMigration + 1), // too many
        QByteArray("PK\x03\x04 anything else"),
    };
    for (const QByteArray &bytes : reasons) {
        const Migration from = readMigration(link(bytes));
        EXPECT_EQ(from.found.error, s("text")) << bytes.left(40).toHex().constData();
        EXPECT_TRUE(from.found.logins.isEmpty() && from.found.skipped.isEmpty());
    }
    const QString good = link(one);
    for (const QString &text : {QString(good).replace(s("offline"), s("online")), QString(good).replace(s("data="), s("date=")), good.left(good.size() - 9), good + s("%"), good + s("*"), good + QString(kMaxOtpText, QLatin1Char('A')),
                                s("otpauth-migration://offline"), s("otpauth-migration://offline?data="), s("otpauth-migration://offline?data=%FF%FE")})
        EXPECT_EQ(readMigration(text).found.error, s("text")) << qPrintable(text.left(120));
    // (as many as may be are read: none of them may be twice for that)
    QByteArray most;
    for (int i = 0; i < 40; ++i)
        most += account("ana" + QByteArray::number(i), "A");
    EXPECT_EQ(readMigration(link(most)).found.logins.size(), 40);
    EXPECT_EQ(readMigration(link(field(1, QByteArray()).repeated(kMaxMigration) + field(2, 1))).found.skipped.size(), kMaxMigration);
    // Numbers of parts that mean nothing say nothing.
    for (const QByteArray &parts : {field(3, 2) + field(4, 2), field(3, 0), field(3, ~quint64(0)) + field(4, 5), field(3, 101)})
        EXPECT_EQ(readMigration(link(one + parts)).parts, 1);
}

// A good code with bytes changed, cut and put in: always an answer, soon, and what comes out can be kept.
TEST(OtpMigration, AnythingAtAll)
{
    std::mt19937 random(20260706);
    QByteArray whole = account("Mail:ana@example.org", "Mail") + account("ana", "Bank", kKey, 2, 2) + field(3, 2) + field(4, 1);
    QElapsedTimer clock;
    clock.start();
    int kept = 0;
    const int turns = qEnvironmentVariableIsSet("GF_FUZZ_TURNS") ? qEnvironmentVariableIntValue("GF_FUZZ_TURNS") : 4000;
    for (int i = 0; i < turns; ++i) {
        QByteArray bytes = whole;
        for (int n = int(random() % 4) + 1; n > 0 && !bytes.isEmpty(); --n) {
            const auto at = qsizetype(random() % quint32(bytes.size()));
            switch (random() % 4) {
            case 0:
                bytes[at] = char(random());
                break;
            case 1:
                bytes.truncate(at);
                break;
            case 2:
                bytes.insert(at, char(random()));
                break;
            default:
                bytes.remove(at, 1);
            }
        }
        QString text = link(bytes);
        if (random() % 8 == 0)
            text[qsizetype(random() % quint32(text.size()))] = QChar(ushort(random()));
        const Migration from = readMigration(text);
        EXPECT_TRUE(from.found.error.isEmpty() || (from.found.logins.isEmpty() && from.found.skipped.isEmpty()));
        EXPECT_TRUE(from.part >= 1 && from.part <= from.parts);
        for (const Login &login : from.found.logins) {
            Otp otp;
            EXPECT_EQ(readOtp(login.code, &otp), OtpError::None);
            ++kept;
        }
    }
    EXPECT_GT(kept, turns / 10);
    EXPECT_LT(clock.elapsed(), 30000);
}
