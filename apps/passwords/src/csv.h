// The CSV files that browsers and password managers write (docs/specs/passwords.md section "Import and export"): read within bounds, compared with
// what the Vault holds, and written. The file is untrusted text; it holds passwords in clear.
#pragma once

#include "passwordlogic.h"

#include <QList>
#include <QString>

namespace passwords {

constexpr qint64 kMaxFile = 4 * 1024 * 1024;
constexpr int kMaxRows = 10000;
constexpr int kMaxFields = 64;
constexpr int kMaxField = 16 * 1024;
// The addresses of one login of Bitwarden's; a row with more is no login of a person's.
constexpr int kMaxAddresses = 100;

struct Login
{
    // "": the line has no website; what it has is the code of an account that stands alone.
    QString site;
    QString user;
    // "": the line only has a code to give.
    QString password;
    // The address that is kept of its one-time code (otp.h), "" when it has none.
    QString code = {};
    // It has one, that cannot be kept.
    bool otherCode = false;
    // What the site calls itself, for a code that stands alone.
    QString issuer = {};
    // The line has a password too, that has no website and is not kept.
    bool passwordLeft = false;
};

struct CsvLogins
{
    // "" when it was read; else "big" (past a bound), "text" (not UTF-8 text, or its quotes do not close) or "columns" (no address or no password column).
    QString error;
    QList<Login> logins;
    // Why the other lines are not kept: "site" (no website's address), "many" (past kMaxAddresses), "password" (none, or one that cannot be kept), "code" (no password, and a
    // code that cannot be kept), "user"; or the file has these names before, and the first is kept: "twice" (it has all this line has), "otherLine", "otherKey".
    // {the address as the file gives it, bounded; the user; the reason; it has a password, that is not kept; it has a code, that is not kept}
    struct Skipped
    {
        QString site, user, why;
        bool password = false;
        bool code = false;
    };
    QList<Skipped> skipped;
};

// Chromium and Chrome (name,url,username,password,note), Firefox (url,username,password,…), Bitwarden (…,type,…,login_uri,login_username,
// login_password,login_totp) and those that write the key of a one-time code the same way (totp, otpauth): the columns are found by their names.
CsvLogins readCsv(const QByteArray &bytes, bool plainVault = false);

// The same columns as Chromium's, which the browsers and Sanaga read back. The one-time codes are not in it: the window says so.
QByteArray writeCsv(const QList<Login> &logins);

void wipe(QList<Login> &logins);

} // namespace passwords
