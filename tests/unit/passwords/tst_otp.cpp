// The one-time codes (docs/specs/passwords.md section "One-time codes"; ADR-0125): the vectors of RFC 6238, what a site or a person may write, and what is refused.
#include "otp.h"

#include "fakevault.h"
#include "otppicture.h"
#include "recognition.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QProcess>
#include <QTemporaryDir>
#include <gtest/gtest.h>
#include <random>
#include <string>

using namespace passwords;

namespace {
// The key of the RFCs, "12345678901234567890", as a site writes it.
const char kKey[] = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";

OtpError error(const QString &text)
{
    Otp otp;
    const OtpError out = readOtp(text, &otp);
    EXPECT_EQ(otp.key.isEmpty(), out != OtpError::None) << qPrintable(text);
    return out;
}
Otp read(const QString &text)
{
    Otp otp;
    EXPECT_EQ(readOtp(text, &otp), OtpError::None) << qPrintable(text);
    return otp;
}
QString address(const QString &parameters, const QString &label = s("Site:ana"))
{
    return s("otpauth://totp/") + label + s("?secret=") + s(kKey) + parameters;
}
} // namespace

// RFC 6238, appendix B.
TEST(Otp, TheCodesOfTheStandard)
{
    struct Row
    {
        qint64 at;
        const char *sha1, *sha256, *sha512;
    };
    const Row rows[] = {{59, "94287082", "46119246", "90693936"},          {1111111109, "07081804", "68084774", "25091201"},  {1111111111, "14050471", "67062674", "99943326"},
                        {1234567890, "89005924", "91819424", "93441116"}, {2000000000, "69279037", "90698825", "38618901"}, {20000000000, "65353130", "77737706", "47863826"}};
    const QByteArray digits = "1234567890";
    Otp otp;
    otp.digits = 8;
    for (const Row &row : rows) {
        otp.algorithm = QCryptographicHash::Sha1;
        otp.key = digits.repeated(2);
        EXPECT_EQ(otpCode(otp, row.at), s(row.sha1)) << row.at;
        otp.algorithm = QCryptographicHash::Sha256;
        otp.key = digits.repeated(4).left(32);
        EXPECT_EQ(otpCode(otp, row.at), s(row.sha256)) << row.at;
        otp.algorithm = QCryptographicHash::Sha512;
        otp.key = digits.repeated(7).left(64);
        EXPECT_EQ(otpCode(otp, row.at), s(row.sha512)) << row.at;
    }
    // Six and seven digits are the end of the same number, with its zeros.
    otp = read(s(kKey));
    EXPECT_EQ(otpCode(otp, 59), s("287082"));
    EXPECT_EQ(otpCode(otp, 1111111109), s("081804"));
    otp.digits = 7;
    EXPECT_EQ(otpCode(otp, 1111111109), s("7081804"));
}

TEST(Otp, TheTimeThatIsLeft)
{
    Otp otp = read(s(kKey));
    EXPECT_EQ(otpLeft(otp, 0), 30);
    EXPECT_EQ(otpLeft(otp, 29), 1);
    EXPECT_EQ(otpLeft(otp, 30), 30);
    EXPECT_EQ(otpCode(otp, 30), otpCode(otp, 59));
    EXPECT_NE(otpCode(otp, 59), otpCode(otp, 60));
    otp.period = 60;
    EXPECT_EQ(otpLeft(otp, 59), 1);
    EXPECT_EQ(otpCode(otp, 0), otpCode(otp, 59));
    // A clock before 1970 is a clock that is wrong: there is an answer all the same.
    EXPECT_EQ(otpLeft(otp, -5), 60);
    EXPECT_EQ(otpCode(otp, -5), otpCode(otp, 0));
}

TEST(Otp, AKeyAsPeopleTypeIt)
{
    const QByteArray key = "12345678901234567890";
    for (const char *text : {"GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", "gezd gnbv gy3t qojq gezd gnbv gy3t qojq", "  GEZD-GNBV-GY3T-QOJQ-GEZD-GNBV-GY3T-QOJQ\n", "GEZDGNBV\u00a0GY3TQOJQ\u2009GEZDGNBVGY3TQOJQ===="})
        EXPECT_EQ(read(s(text)).key, key) << text;
    // Twenty-six letters are sixteen bytes: two bits are left over, whatever they are.
    EXPECT_EQ(read(s("ABCDEFGHIJKLMNOPQRSTUVWXYZ")).key, read(s("ABCDEFGHIJKLMNOPQRSTUVWXYY")).key);
    EXPECT_EQ(read(s("ABCDEFGHIJKLMNOPQRSTUVWXYZ")).key.size(), 16);

    EXPECT_EQ(error(QString()), OtpError::Empty);
    EXPECT_EQ(error(s("   ")), OtpError::Empty);
    EXPECT_EQ(error(s("====")), OtpError::Empty);
    // 0, 1, 8 and 9 are none of the letters; nor is anything that looks like one.
    for (const char *text : {"GEZDGNBVGY3TQOJ0", "GEZDGNBVGY3TQOJ1", "GEZDGNBVGY3TQOJ8", "password with spaces!", "GEZDGNBVGY3TQOJ\u0410", "\u0261ezdgnbvgy3tqojq", "287 082 111 222 333 444"})
        EXPECT_EQ(error(s(text)), OtpError::Key) << text;
    EXPECT_EQ(error(s("GEZDGNBV")), OtpError::Short);
    EXPECT_EQ(error(s("correcthorse")), OtpError::Short);
    EXPECT_EQ(error(QString(205, QLatin1Char('A'))), OtpError::None); // 128 bytes
    EXPECT_EQ(error(QString(207, QLatin1Char('A'))), OtpError::Long);
    EXPECT_EQ(error(QString(kMaxOtpText + 1, QLatin1Char('A'))), OtpError::Long);
}

TEST(Otp, AnAddress)
{
    Otp otp = read(address(s("&issuer=Site&algorithm=SHA1&digits=6&period=30")));
    EXPECT_EQ(otp.key, "12345678901234567890");
    EXPECT_EQ(otp.issuer, s("Site"));
    EXPECT_EQ(otp.account, s("ana"));
    EXPECT_EQ(otpAddress(otp), address(s("&issuer=Site")));

    // The scheme and the kind in any case; "%3A" for the colon; the parameter wins over the label; "+" is a plus.
    otp = read(s("OTPAUTH://TOTP/My%20Site%3Aana%40example.org?secret=gezdgnbvgy3tqojq&issuer=The%20Site&foo=bar&image=https%3A%2F%2Fx.example%2Fi.png"));
    EXPECT_EQ(otp.issuer, s("The Site"));
    EXPECT_EQ(otp.account, s("ana@example.org"));
    otp = read(address({}, s("a+b@example.org")));
    EXPECT_EQ(otp.issuer, QString());
    EXPECT_EQ(otp.account, s("a+b@example.org"));
    otp = read(address({}, QString()));
    EXPECT_EQ(otp.issuer + otp.account, QString());
    otp = read(s("otpauth://totp?secret=GEZDGNBVGY3TQOJQ&issuer=Site"));
    EXPECT_EQ(otp.issuer, s("Site"));

    for (const char *name : {"SHA256", "sha256", "SHA-256", "HmacSHA256", "HMAC-SHA-256"})
        EXPECT_EQ(read(address(s("&algorithm=") + s(name))).algorithm, QCryptographicHash::Sha256) << name;
    otp = read(address(s("&algorithm=SHA512&digits=8&period=60")));
    EXPECT_EQ(otp.algorithm, QCryptographicHash::Sha512);
    EXPECT_EQ(otp.digits, 8);
    EXPECT_EQ(otp.period, 60);

    EXPECT_EQ(error(s("otpauth://hotp/Site:ana?secret=GEZDGNBVGY3TQOJQ&counter=0")), OtpError::Counter);
    for (const char *text : {"otpauth://steam/ana?secret=GEZDGNBVGY3TQOJQ", "otpauth:///ana?secret=GEZDGNBVGY3TQOJQ", "steam://GEZDGNBVGY3TQOJQ", "https://mail.example/?secret=GEZDGNBVGY3TQOJQ", "file:///etc/passwd",
                             "otpauth://totp:x/ana?secret=GEZDGNBVGY3TQOJQ"})
        EXPECT_EQ(error(s(text)), OtpError::Kind) << text;
    for (const char *name : {"MD5", "SHA", "SHA3-256", "HMAC", "SHA224"})
        EXPECT_EQ(error(address(s("&algorithm=") + s(name))), OtpError::Algorithm) << name;
    for (const char *digits : {"5", "9", "0", "-6", "six", "99999999999"})
        EXPECT_EQ(error(address(s("&digits=") + s(digits))), OtpError::Digits) << digits;
    for (const char *period : {"0", "9", "301", "-30", "x", "4294967326"})
        EXPECT_EQ(error(address(s("&period=") + s(period))), OtpError::Period) << period;
    EXPECT_EQ(error(s("otpauth://totp/ana")), OtpError::Empty);
    EXPECT_EQ(error(s("otpauth://totp/ana?secret=")), OtpError::Empty);
    EXPECT_EQ(error(s("otpauth://totp/ana?secret=GEZD!NBVGY3TQOJQ")), OtpError::Key);
    EXPECT_EQ(error(s("otpauth://totp/ana?secret=GEZDGNBV")), OtpError::Short);
}

// The names come from a site or from a picture: they are shown, and are what the Vault finds the code by.
TEST(Otp, NamesFromElsewhere)
{
    const Otp otp = read(address(s("&issuer=Pay%E2%80%AEpal%00%1B%0AInc%20%20"), s("a%0Ab")));
    EXPECT_EQ(otp.issuer, s("Paypal Inc"));
    EXPECT_EQ(otp.account, s("a b"));
    EXPECT_EQ(read(address(s("&issuer=") + QString(3000, QLatin1Char('x')))).issuer.size(), kMaxOtpName);
    // (never half of a character)
    const QString faces = otpName(QString(kMaxOtpName - 1, QLatin1Char('x')) + s("\U0001F600"));
    EXPECT_EQ(faces.size(), kMaxOtpName - 1);
}

// What is kept is read again as it was, and other apps read it.
TEST(Otp, TheFormThatIsKept)
{
    for (const auto &[issuer, account] : QList<std::pair<QString, QString>>{{s("Site"), s("ana")}, {QString(), s("ana")}, {s("Site"), QString()}, {s("A & B = 100 % + #1?/é"), s("ana:maria/x@é.example")}, {QString(), s("a:b")}}) {
        Otp otp = read(s(kKey));
        otp.issuer = issuer;
        otp.account = account;
        otp.algorithm = QCryptographicHash::Sha512;
        otp.digits = 7;
        otp.period = 45;
        const Otp again = read(otpAddress(otp));
        EXPECT_EQ(again.key, otp.key);
        EXPECT_EQ(again.digits, 7);
        EXPECT_EQ(again.period, 45);
        EXPECT_EQ(again.algorithm, QCryptographicHash::Sha512);
        if (!issuer.isEmpty()) {
            EXPECT_EQ(again.issuer, issuer) << qPrintable(otpAddress(otp));
            EXPECT_EQ(again.account, account) << qPrintable(otpAddress(otp));
        }
    }
    EXPECT_EQ(otpKeyText(read(s(kKey))), s("GEZD GNBV GY3T QOJQ GEZD GNBV GY3T QOJQ"));
    // Keys of every length.
    for (int n = kMinOtpKey; n <= kMaxOtpKey; ++n) {
        Otp otp;
        for (int i = 0; i < n; ++i)
            otp.key.append(char(i * 37 + n));
        EXPECT_EQ(read(otpKeyText(otp)).key, otp.key) << n;
        EXPECT_EQ(read(otpAddress(otp)).key, otp.key) << n;
    }
}

// The longest names and the longest key there can be: what is kept is within what is read.
TEST(Otp, TheLongestFormThatIsKept)
{
    const QString longest(kMaxOtpName, QChar(0x5b57)); // three bytes, nine letters in an address
    Otp otp;
    otp.key = QByteArray(kMaxOtpKey, '\xff');
    otp.issuer = otpName(longest + s("more"));
    otp.account = otpName(longest);
    otp.algorithm = QCryptographicHash::Sha256;
    otp.digits = 8;
    otp.period = kMaxOtpPeriod;
    const QString address = otpAddress(otp);
    ASSERT_FALSE(address.isEmpty());
    const Otp again = read(address);
    EXPECT_EQ(again.key, otp.key);
    EXPECT_EQ(again.issuer, longest);
    EXPECT_EQ(again.account, longest);
    EXPECT_TRUE(sameCodes(address, otp));
    otp.period = 60;
    EXPECT_FALSE(sameCodes(address, otp));
    // One that would not be read again is none.
    otp.issuer = longest.repeated(4);
    EXPECT_EQ(otpAddress(otp), QString());
    otp.issuer.clear();
    otp.digits = 9;
    EXPECT_EQ(otpAddress(otp), QString());
}

// Anything: no answer but the ones there are, and what is taken is within the bounds.
TEST(Otp, AnythingAtAll)
{
    std::mt19937 random(6238);
    const QStringList parts{s("otpauth://"), s("totp/"), s("hotp"), s("?secret="), s(kKey), s("&digits="), s("&period="), s("8"), s("-1"), s("%"), s("%00"), s("%ZZ"), s(":"), s("&"), s("="), s("\u202e"), s("é"), s("://"), s("&algorithm=SHA256"),
                            s("&issuer="), s("[::1]"), s("@"), s("#"), QString(QChar(0)), QString(QChar(0xd800)), s("?"), s("/")};
    const int turns = qEnvironmentVariableIntValue("GF_FUZZ_TURNS") > 0 ? qEnvironmentVariableIntValue("GF_FUZZ_TURNS") : 20000;
    int taken = 0;
    for (int turn = 0; turn < turns; ++turn) {
        QString text = turn % 4 == 0 ? QString() : turn % 4 == 1 ? s("otpauth://totp/") : address({});
        for (int i = int(random() % 9); i > 0; --i)
            text += parts.at(int(random() % uint(parts.size())));
        Otp otp;
        if (readOtp(text, &otp) != OtpError::None)
            continue;
        ++taken;
        ASSERT_EQ(checkOtp(otp), OtpError::None);
        ASSERT_EQ(otpCode(otp, qint64(random())).size(), otp.digits) << qPrintable(text);
        ASSERT_EQ(read(otpAddress(otp)).key, otp.key);
        ASSERT_FALSE(otp.issuer.contains(QChar(0x202e)));
    }
    EXPECT_GT(taken, turns / 100);
}

// The picture of a code ------------------------------------------------------------------------------

TEST(OtpPicture, ThePointsOfAPicture)
{
    QImage image(40, 30, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter(&image).fillRect(0, 0, 10, 10, Qt::black);
    const QByteArray points = greyPicture(image);
    ASSERT_TRUE(points.startsWith("P5\n40 30\n255\n")) << points.left(20).constData();
    // What is clear is white.
    EXPECT_EQ(quint8(points.back()), 255);
    EXPECT_EQ(points.at(int(points.size()) - 40 * 30), '\0');

    const QTemporaryDir dir;
    for (const char *format : {"png", "jpg", "bmp", "webp"}) {
        const QString path = dir.filePath(s("code.") + s(format));
        if (!image.convertToFormat(QImage::Format_RGB32).save(path))
            continue; // (a format that this Qt does not write)
        QFile file(path);
        ASSERT_TRUE(file.open(QIODevice::ReadOnly));
        EXPECT_TRUE(greyPicture(file.readAll()).startsWith("P5\n40 30\n")) << format;
    }
    // (Qt writes no GIF)
    const QByteArray gif = QByteArray::fromHex("47494638396101000100800000ffffff00000021f90401000000002c00000000010001000002024401003b");
    EXPECT_TRUE(greyPicture(QByteArray(gif)).startsWith("P5\n1 1\n"));
    // Larger than what the program is given.
    EXPECT_TRUE(greyPicture(QImage(5000, 100, QImage::Format_RGB32)).startsWith("P5\n4096 "));

    EXPECT_TRUE(greyPicture(QImage()).isEmpty());
    EXPECT_TRUE(greyPicture(QByteArray()).isEmpty());
    EXPECT_TRUE(greyPicture(QByteArray("not a picture")).isEmpty());
    // No drawing, no document: only pictures made of points.
    EXPECT_TRUE(greyPicture(QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"30\"><rect width=\"9\" height=\"9\"/></svg>")).isEmpty());
    // A size past the bounds, that a header only claims.
    const QByteArray wide("BM\x36\x00\x00\x00\x00\x00\x00\x00\x36\x00\x00\x00\x28\x00\x00\x00\x00\x00\x01\x00\x00\x00\x01\x00\x01\x00\x18\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00", 54);
    EXPECT_TRUE(greyPicture(QByteArray(wide)).isEmpty());
}

// A file of another kind is not even asked for its size: the decoder of drawings says what is wrong with one that it reads.
TEST(OtpPicture, NoOtherDecoderReadsAFile)
{
    if (!QImageReader::supportedImageFormats().contains("svg"))
        GTEST_SKIP() << "this Qt has no decoder of drawings";
    static int said;
    said = 0;
    const QtMessageHandler before = qInstallMessageHandler([](QtMsgType, const QMessageLogContext &context, const QString &) { said += QByteArray(context.category).startsWith("qt.svg"); });
    const QByteArray drawing("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"30\"><rect width=\"9\" height=\"9\" fill=\"url(#none)\"/></svg>");
    QBuffer buffer;
    buffer.setData(drawing);
    EXPECT_TRUE(QImageReader(&buffer).size().isValid());
    EXPECT_GT(said, 0) << "it would be heard";
    said = 0;
    EXPECT_TRUE(greyPicture(QByteArray(drawing)).isEmpty());
    EXPECT_EQ(said, 0);
    qInstallMessageHandler(before);
}

TEST(OtpPicture, WhatTheProgramSays)
{
    EXPECT_TRUE(otpTexts({}).isEmpty());
    EXPECT_TRUE(otpTexts("QR-Code:https://example.org\nEAN-13:otpauth://totp/x\notpauth://totp/x\n").isEmpty());
    EXPECT_EQ(otpTexts("QR-Code:otpauth://totp/a?secret=B\nQR-Code:otpauth://totp/a?secret=B\n"), QStringList{s("otpauth://totp/a?secret=B")});
    EXPECT_EQ(otpTexts("QR-Code:OTPAUTH://totp/a\nQR-Code:otpauth-migration://offline?data=x\n").size(), 2);
}

namespace {
struct Read
{
    PictureError error = PictureError::None;
    QString text;
    bool done = false;
};
Read readWith(const QString &program, const QByteArray &points)
{
    QObject owner;
    Read out;
    readPicture(&owner, [points] { return points; }, [&](PictureError error, const QString &text) { out = {error, QString(text.constData(), text.size()), true}; }, program);
    QElapsedTimer clock;
    clock.start();
    while (!out.done && clock.elapsed() < 20000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    EXPECT_TRUE(out.done);
    return out;
}
QString script(const QTemporaryDir &dir, const char *name, const QByteArray &body)
{
    QFile file(dir.filePath(s(name)));
    EXPECT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\n" + body + "\n");
    file.close();
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return file.fileName();
}
} // namespace

TEST(OtpPicture, TheProgramGetsThePointsAndNothingElse)
{
    const QTemporaryDir dir;
    const QString seen = dir.filePath(s("seen")), given = dir.filePath(s("given"));
    const QString program = script(dir, "zbarimg", "echo \"$*\" >'" + seen.toUtf8() + "'; cat >'" + given.toUtf8() + "'; echo 'QR-Code:otpauth://totp/a?secret=B'");
    const Read read = readWith(program, "P5 points");
    EXPECT_EQ(read.error, PictureError::None);
    EXPECT_EQ(read.text, s("otpauth://totp/a?secret=B"));
    QFile arguments(seen), points(given);
    ASSERT_TRUE(arguments.open(QIODevice::ReadOnly) && points.open(QIODevice::ReadOnly));
    EXPECT_EQ(QString::fromUtf8(arguments.readAll()).trimmed(), preview::recognitionCommand(s("qr"), QString()).arguments.join(QLatin1Char(' ')));
    EXPECT_EQ(points.readAll(), "P5 points");

    EXPECT_EQ(readWith(script(dir, "nothing", "cat >/dev/null; exit 4"), "P5").error, PictureError::NoCode);
    EXPECT_EQ(readWith(script(dir, "broken", "cat >/dev/null; echo 'QR-Code:otpauth://totp/a?secret=B'; exit 1"), "P5").error, PictureError::Unreadable);
    EXPECT_EQ(readWith(script(dir, "two", "cat >/dev/null; echo QR-Code:otpauth://a; echo QR-Code:otpauth://b"), "P5").error, PictureError::Several);
    EXPECT_EQ(readWith(dir.filePath(s("absent")), "P5").error, PictureError::NoProgram);
    EXPECT_EQ(readWith(program, {}).error, PictureError::Unreadable);
}

// With the two programs of the system, where they are: a code made as "Show the Setup Key" does is read as one that a site shows.
TEST(OtpPicture, ARealCode)
{
    if (!QFile::exists(s("/usr/bin/zbarimg")) || !QFile::exists(s("/usr/bin/qrencode")))
        GTEST_SKIP() << "zbar or qrencode is not installed";
    const QString text = address(s("&issuer=Caf%C3%A9&digits=8"), s("Caf%C3%A9:ana%40example.org"));
    QProcess qrencode;
    qrencode.start(s("/usr/bin/qrencode"), {s("-t"), s("PNG"), s("-s"), s("4"), s("-o"), s("-")});
    ASSERT_TRUE(qrencode.waitForStarted());
    qrencode.write(text.toUtf8());
    qrencode.closeWriteChannel();
    ASSERT_TRUE(qrencode.waitForFinished());
    const QByteArray png = qrencode.readAllStandardOutput();
    ASSERT_TRUE(png.startsWith("\x89PNG"));
    const Read read = readWith({}, greyPicture(QByteArray(png)));
    EXPECT_EQ(read.error, PictureError::None);
    EXPECT_EQ(read.text, text);
}
