// The CSV files of browsers and password managers (docs/specs/passwords.md section "Import and export"), the hostile ones too.
#include "csv.h"

#include <QElapsedTimer>

#include <gtest/gtest.h>

using namespace passwords;

namespace {
QString s(const char *text)
{
    return QString::fromUtf8(text);
}
// "site|user|password" of each login, then "-why|site|user" of each line that is not kept.
QStringList read(const QByteArray &bytes)
{
    const CsvLogins file = readCsv(bytes);
    if (!file.error.isEmpty())
        return {QStringLiteral("error ") + file.error};
    QStringList out;
    for (const Login &login : file.logins)
        out.append(login.site + QLatin1Char('|') + login.user + QLatin1Char('|') + login.password);
    for (const CsvLogins::Skipped &one : file.skipped)
        out.append(QLatin1Char('-') + one.why + QLatin1Char('|') + one.site + QLatin1Char('|') + one.user);
    return out;
}
} // namespace

TEST(Csv, TheFilesOfTheBrowsersAndOfBitwarden)
{
    // Chrome and Chromium.
    EXPECT_EQ(read("name,url,username,password,note\r\nexample.com,https://example.com/login,ana,\"a,\"\"b\"\"\",\r\n,http://nas.local:8080/,,secret,\"two\nlines\"\r\n"),
              (QStringList{s("https://example.com|ana|a,\"b\""), s("http://nas.local:8080||secret")}));
    // Firefox: every field quoted, other columns after.
    EXPECT_EQ(read("\"url\",\"username\",\"password\",\"httpRealm\",\"formActionOrigin\",\"guid\",\"timeCreated\",\"timeLastUsed\",\"timePasswordChanged\"\n"
                   "\"https://example.com\",\"ana\",\"été ☀\",,\"https://example.com\",\"{1}\",\"1\",\"2\",\"3\"\n"),
              (QStringList{s("https://example.com|ana|été ☀")}));
    // Bitwarden: a card and a note are no logins, and a login may have several addresses.
    EXPECT_EQ(read("\xef\xbb\xbf" "folder,favorite,type,name,notes,fields,reprompt,login_uri,login_username,login_password,login_totp\n"
                   ",,login,Example,,,0,\"https://example.com/a,https://www.example.com,example.com/b\",ana,secret,\n,,note,My note,text,,0,,,,\n"),
              (QStringList{s("https://example.com|ana|secret"), s("https://www.example.com|ana|secret"), s("-site|My note|")}));
}

// The key of a one-time code, in the column that Bitwarden and others give it.
TEST(Csv, TheOneTimeCodes)
{
    const auto codes = [](const QByteArray &bytes) {
        QStringList out;
        for (const Login &login : readCsv(bytes).logins)
            out.append(QStringList{login.site, login.user, login.password, login.code, login.issuer, login.otherCode ? s("other") : QString()}.join(QLatin1Char('|')));
        return out;
    };
    const QByteArray bitwarden = "folder,favorite,type,name,notes,fields,reprompt,login_uri,login_username,login_password,login_totp\n";
    EXPECT_EQ(codes(bitwarden + ",,login,One,,,0,https://a.example,ana,p,gezd gnbv gy3t qojq\n"
                                ",,login,Two,,,0,https://b.example,ana,p,\"otpauth://totp/B:ana?secret=GEZDGNBVGY3TQOJQ&issuer=B&digits=8\"\n"
                                ",,login,Three,,,0,https://c.example,ana,p,steam://GEZDGNBVGY3TQOJQ\n"
                                ",,login,Four,,,0,https://d.example,ana,,GEZDGNBVGY3TQOJQ\n"
                                ",,login,Five,,,0,,ana,,GEZDGNBVGY3TQOJQ\n"
                                ",,login,Six,,,0,,ana,p,\"otpauth://totp/Site:maria?secret=GEZDGNBVGY3TQOJQ\"\n"),
              (QStringList{s("https://a.example|ana|p|otpauth://totp/a.example:ana?secret=GEZDGNBVGY3TQOJQ&issuer=a.example||"),
                           s("https://b.example|ana|p|otpauth://totp/B:ana?secret=GEZDGNBVGY3TQOJQ&issuer=B&digits=8||"), s("https://c.example|ana|p|||other"),
                           s("https://d.example|ana||otpauth://totp/d.example:ana?secret=GEZDGNBVGY3TQOJQ&issuer=d.example||"), s("|ana||otpauth://totp/Five:ana?secret=GEZDGNBVGY3TQOJQ&issuer=Five|Five|"),
                           s("|maria||otpauth://totp/Site:maria?secret=GEZDGNBVGY3TQOJQ&issuer=Site|Site|")}));
    // Other programs' names for it.
    for (const char *name : {"totp", "otpauth", "OTP"})
        EXPECT_EQ(codes("title,url,username,password," + QByteArray(name) + "\nA,https://a.example,ana,p,GEZDGNBVGY3TQOJQ\n").size(), 1) << name;
    EXPECT_TRUE(codes("url,username,password,totp\nhttps://a.example,ana,p,GEZDGNBVGY3TQOJQ\n").constFirst().contains(s("secret=")));
    // What is not kept, and why. (a password that cannot be kept does not take the code with it)
    EXPECT_EQ(read("name,url,username,password,totp\nA,https://a.example,ana,,nonsense!\nB,,ana,,\n,,,,GEZDGNBVGY3TQOJQ\nC,,ana,,GEZDGNBVGY3TQOJQ\nC,,ana,,GEZDGNBVGY3TQOJQ\nD,https://d.example,ana,\"p\tq\",GEZDGNBVGY3TQOJQ\n"),
              (QStringList{s("|ana|"), s("https://d.example|ana|"), s("-code|https://a.example|ana"), s("-site|B|ana"), s("-site||"), s("-twice|C|ana"), s("-password|https://d.example|ana")}));
    // Never in what is exported.
    Login login{s("https://a.example"), s("ana"), s("p"), s("otpauth://totp/a?secret=GEZDGNBVGY3TQOJQ")};
    EXPECT_FALSE(writeCsv({login}).contains("GEZD"));
    EXPECT_FALSE(writeCsv({login}).contains("otp"));
}

TEST(Csv, WhatIsNotKeptIsSaid)
{
    EXPECT_EQ(read("url,username,password\nandroid://x@com.app/,ana,p\nhttps://a.example,ana,\nhttps://a.example,\"a\nb\",p\nhttps://a.example,ana,p\nhttps://A.example/,ana,q\nhttps://a.example,bob,\"p\tq\"\n"
                   "sanaga://sync,,phrase\nhttps://api.anthropic.com,,key\nhttps://b.example\n"),
              (QStringList{s("https://a.example|ana|p"), s("-site|android://x@com.app/|ana"), s("-password|https://a.example|ana"), s("-user|https://a.example|a b"), s("-twice|https://a.example|ana"),
                           s("-password|https://a.example|bob"), s("-site|sanaga://sync|"), s("-site|https://api.anthropic.com|"), s("-password|https://b.example|")}));
}

TEST(Csv, HostileFiles)
{
    EXPECT_EQ(read(""), QStringList{s("error columns")});
    EXPECT_EQ(read("a,b,c\n1,2,3\n"), QStringList{s("error columns")});
    EXPECT_EQ(read("url,username\nhttps://a.example,ana\n"), QStringList{s("error columns")});
    EXPECT_EQ(read("url,username,password\nhttps://a.example,ana,\"never closed\n"), QStringList{s("error text")});
    EXPECT_EQ(read(QByteArray("url,username,password\nhttps://a.example,a\0b,p\n", 44)), QStringList{s("error text")});
    EXPECT_EQ(read("url,username,password\nhttps://a.example,\xff\xfe,p\n"), QStringList{s("error text")});
    EXPECT_EQ(read("PNG\r\n\x1a\n"), QStringList{s("error columns")});

    // Past each bound.
    EXPECT_EQ(read(QByteArray(kMaxFile + 1, 'a')), QStringList{s("error big")});
    EXPECT_EQ(read(QByteArray("url,password\n") + QByteArray(kMaxFields + 1, ',')), QStringList{s("error big")});
    EXPECT_EQ(read(QByteArray("url,password\nhttps://a.example,\"") + QByteArray(kMaxField + 1, 'a') + "\"\n"), QStringList{s("error big")});
    QByteArray rows("url,username,password\n");
    for (int i = 0; i < kMaxRows; ++i)
        rows += "https://a.example,u" + QByteArray::number(i) + ",p\n";
    EXPECT_EQ(readCsv(rows).logins.size(), kMaxRows);
    EXPECT_EQ(read(rows + "https://b.example,u,p\n"), QStringList{s("error big")});
    // A row with more addresses than a login has is left out.
    const auto addresses = [](int count) {
        QByteArrayList out;
        for (int i = 0; i < count; ++i)
            out.append(QByteArray::number(i) + ".a");
        return '"' + out.join(',') + '"';
    };
    const QByteArray columns("type,login_uri,login_username,login_password\n");
    EXPECT_EQ(readCsv(columns + "login," + addresses(kMaxAddresses) + ",ana,p\n").logins.size(), kMaxAddresses);
    const CsvLogins over = readCsv(columns + "login," + addresses(kMaxAddresses + 1) + ",ana,p\nlogin,https://a.example,ana,p\n");
    EXPECT_EQ(over.logins.size(), 1);
    ASSERT_EQ(over.skipped.size(), 1);
    EXPECT_EQ(over.skipped.constFirst().why, s("many"));
    // Few rows that would make very many logins, and rows whose addresses are all the same, which make one each.
    QByteArray many = columns, same = columns;
    for (int i = 0; i < 2 * kMaxRows / kMaxAddresses + 1; ++i) {
        many += "login," + addresses(kMaxAddresses) + ",u" + QByteArray::number(i) + ",p\n";
        same += "login,\"" + QByteArray("a.a,").repeated(kMaxAddresses - 1) + "a.a\",u" + QByteArray::number(i) + ",p\n";
    }
    EXPECT_EQ(read(many), QStringList{s("error big")});
    EXPECT_EQ(read(same), QStringList{s("error big")});
    // The notes of Bitwarden are no logins: their addresses are not read, however many there are (a file of 4 MiB took 15 seconds).
    QByteArray notes = columns;
    const QByteArray note = "note,\"" + QByteArray("a.a,").repeated(2700) + "\",ana,p\n";
    while (notes.size() + note.size() < kMaxFile)
        notes += note;
    QElapsedTimer clock;
    clock.start();
    EXPECT_GT(readCsv(notes).skipped.size(), 300);
    EXPECT_LT(clock.elapsed(), 5000);

    // What is shown of a line is bounded and on one line.
    const CsvLogins file = readCsv("url,username,password\n\"x\n" + QByteArray(5000, 'y') + "\"," + QByteArray(5000, 'z') + ",p\n");
    ASSERT_EQ(file.skipped.size(), 1);
    EXPECT_LE(file.skipped.constFirst().site.size(), 200);
    EXPECT_LE(file.skipped.constFirst().user.size(), 200);
    EXPECT_FALSE(file.skipped.constFirst().site.contains(QLatin1Char('\n')));
}

TEST(Csv, ANameThatReadsAsAnotherIsLeftOut)
{
    EXPECT_EQ(read("url,username,password\nhttps://a.example,ana\u202emoc.elpmaxe,p\nhttps://a.example\u202e/,bob,p\nhttps://a.example,zoe,p\u202e\n"),
              (QStringList{s("https://a.example|zoe|p\u202e"), s("-user|https://a.example|anamoc.elpmaxe"), s("-site|https://a.example/|bob")}));
}

TEST(Csv, WhatIsExportedComesBack)
{
    const QList<Login> logins{{s("https://example.com"), s("ana"), s("a,\"b\" 'c' ; =1+1")}, {s("http://nas.local:8080"), QString(), s("été ☀")}};
    const QByteArray text = writeCsv(logins);
    EXPECT_TRUE(text.startsWith("name,url,username,password\n\"example.com\",\"https://example.com\",\"ana\",\"a,\"\"b\"\" 'c' ; =1+1\"\n"));
    EXPECT_EQ(read(text), (QStringList{s("https://example.com|ana|a,\"b\" 'c' ; =1+1"), s("http://nas.local:8080||été ☀")}));
}
