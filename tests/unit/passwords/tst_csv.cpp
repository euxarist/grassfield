// The CSV files of browsers and password managers (docs/specs/passwords.md section "Import and export"), the hostile ones too.
#include "csv.h"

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
    // Few rows that would make very many logins.
    QByteArray many("login_uri,login_username,login_password\n");
    for (int i = 0; i < 40; ++i) {
        many += '"';
        for (int j = 0; j < 2000; ++j)
            many += QByteArray::number(j, 36) + ".a,";
        many += "\",u" + QByteArray::number(i) + ",p\n";
    }
    EXPECT_EQ(read(many), QStringList{s("error big")});

    // What is shown of a line is bounded and on one line.
    const CsvLogins file = readCsv("url,username,password\n\"x\n" + QByteArray(5000, 'y') + "\"," + QByteArray(5000, 'z') + ",p\n");
    ASSERT_EQ(file.skipped.size(), 1);
    EXPECT_LE(file.skipped.constFirst().site.size(), 200);
    EXPECT_LE(file.skipped.constFirst().user.size(), 200);
    EXPECT_FALSE(file.skipped.constFirst().site.contains(QLatin1Char('\n')));
}

TEST(Csv, WhatIsExportedComesBack)
{
    const QList<Login> logins{{s("https://example.com"), s("ana"), s("a,\"b\" 'c' ; =1+1")}, {s("http://nas.local:8080"), QString(), s("été ☀")}};
    const QByteArray text = writeCsv(logins);
    EXPECT_TRUE(text.startsWith("name,url,username,password\n\"example.com\",\"https://example.com\",\"ana\",\"a,\"\"b\"\" 'c' ; =1+1\"\n"));
    EXPECT_EQ(read(text), (QStringList{s("https://example.com|ana|a,\"b\" 'c' ; =1+1"), s("http://nas.local:8080||été ☀")}));
}
