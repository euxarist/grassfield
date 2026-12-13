#pragma once

#include "systembus.h"

#include <QJsonObject>
#include <QString>
#include <QVariant>
#include <QVariantMap>

#include <functional>

// Settings > Users (owner decision Q-59, ADR-0077): the accounts of this computer through AccountsService
// (org.freedesktop.Accounts on the system bus), which asks polkit itself for every change (its own actions:
// org.freedesktop.accounts.user-administration, change-own-user-data, change-own-password). Grassfield runs nothing as root
// for it: no helper, no rule, no file written under /var/lib or /etc. Who is signed in comes from logind
// (org.freedesktop.login1, ListUsers: a read). Security-sensitive (R12): every change here is reviewed as such.
//
// The logic talks to a BusCaller (systembus.h), so the unit tests run it against a canned AccountsService
// (tests/unit/settings/tst_accounts.cpp) and the integration test against a fake one on a private bus
// (tests/integration/settings_accounts.sh); what the machine itself answers (a name already used, the password's quality, its
// hash, the picture's copy) comes through AccountsHost, which the tests replace.
namespace grassfield::settings {

// A login name Settings may create: 1 to 32 of [a-z0-9_-], starting with a lower-case letter or '_' (useradd's own rule
// without its trailing '$' of machine accounts).
bool isLoginName(const QString &name);

// A full name: 1 to 128 characters, no control character, no ':' (the passwd separator) and no ',' (AccountsService refuses it:
// the GECOS field's separator; the login screen reads the name up to its first comma).
bool isFullName(const QVariant &value);

// A password as the page passes it: a string of 1 to 512 characters without NUL or a line break.
bool isAccountPassword(const QVariant &value);

// accountsState: {"self": <the uid of this process>,
//                 "accounts": [{"uid", "name" (the login name), "fullName", "admin" (AccountType 1: a member of wheel),
//                              "picture" (AccountsService's picture of the account, only /var/lib/AccountsService/icons/<login>
//                              as a regular file of at most kMaxPictureBytes, else ""), "self" (the account Settings runs in),
//                              "signedIn" (logind lists it), "locked", "homed" (systemd-homed manages it)}],
//                 "admins": <the number of administrator accounts listed>,
//                 "signedInKnown": <logind answered>}
// Person accounts only: AccountsService's ListCachedUsers without its system accounts (SystemAccount) and without uid 0.
// `pictureExists` says whether a picture path is a regular file that may be shown (the tests give their own).
StateResult accountsState(BusCaller &bus, quint64 selfUid, const std::function<bool(const QString &)> &pictureOk = {});

// The guards, on the state as accountsState gives it ("" when allowed, else the written reason):
//   removalProblem   the account is not listed, is the one Settings runs in, is signed in, or is the only administrator
//   demotionProblem  the account is not listed, or is the only administrator
// Settings asks them twice: the page greys the button and says why, and runAccountAction reads the state again before it acts.
QString removalProblem(const QJsonObject &state, quint64 uid);
QString demotionProblem(const QJsonObject &state, quint64 uid);

// What the actions need of the machine. The tests give their own; systemAccountsHost() is the real one.
struct AccountsHost {
    quint64 selfUid = 0;
    // A user or a group of that name exists already (useradd also makes a group of the login's name).
    std::function<bool(const QString &login)> nameTaken;
    // "" when the password may be used for `login`, else the written reason; `detail` takes libpwquality's own words.
    std::function<QString(const QString &password, const QString &login, QString *detail)> passwordProblem;
    // The password hashed as /etc/shadow holds it (crypt(3), yescrypt as login.defs says), "" when it could not be.
    std::function<QString(const QString &password)> hash;
    // A private PNG copy of a picture the person chose (preparePicture), the copy's path in `copy`; "" or the written reason.
    std::function<QString(const QString &source, QString *copy)> preparePicture;
    // Whether a picture path may be shown (accountsState's pictureOk).
    std::function<bool(const QString &path)> pictureOk;
};
AccountsHost systemAccountsHost();

// The picture rules (ADR-0077 "The picture"): `source` is an absolute path to a regular file (never followed through a link,
// never a FIFO or a device), of at most kMaxSourceBytes, a PNG or a JPEG by its first bytes, at most kMaxSourceSide pixels a side;
// it is decoded here, cut to its centre square, scaled to at most kPictureSide pixels a side and written as a new PNG (no
// metadata of the original: no location, no camera) to a file of mode 0600 in `dir`. AccountsService then copies that file
// itself, reading it as the caller (SetIconFile); the copy is removed once it answered.
inline constexpr qint64 kMaxSourceBytes = 20 * 1024 * 1024;
inline constexpr int kMaxSourceSide = 8192;
inline constexpr int kPictureSide = 256;
// AccountsService's own limit on an icon file is 1 MiB; a 256 x 256 PNG stays far under it.
inline constexpr qint64 kMaxPictureBytes = 1024 * 1024;
QString preparePicture(const QString &source, const QString &dir, QString *copy);

// The reads a dev session may send (systembus.h isReadOnlyCall): AccountsService's properties, ListCachedUsers, FindUserById,
// FindUserByName, and logind's ListUsers.
bool isAccountsReadCall(const QString &service, const QString &iface, const QString &member);

// Whether an op is one of these (account.*), and whether it is well formed (validAction's part for them):
//   account.create {name, fullName, password, admin}   CreateUser(name, fullName, admin ? 1 : 0), then SetPassword(hash, "")
//                                                      on the new account; when SetPassword fails the new account is
//                                                      removed again with its home folder (DeleteUser(uid, true)): nothing is
//                                                      left half made
//   account.delete {uid, keepHome}                     DeleteUser(uid, !keepHome), after removalProblem
//   account.setAdmin {uid, admin}                      SetAccountType(admin ? 1 : 0), after demotionProblem when it removes it
//   account.setName {uid, fullName}                    SetRealName(fullName)
//   account.setPassword {uid, password}                SetPassword(hash, "") (the account's own: change-own-password, which
//                                                      AccountsService's policy gives to administrators only)
//   account.setPicture {uid, file}                     SetIconFile(<the private copy of `file`>)
// Every uid must be one of accountsState's accounts, read again here; nothing else may ride along in the map.
bool isAccountAction(const QVariantMap &op);
bool validAccountAction(const QVariantMap &op);

// One action; "" on success, else the written reason (a service's own words marked raw, systembus.h rawReason). Passwords are
// never logged and never part of an answer.
QString runAccountAction(BusCaller &bus, const QVariantMap &op, const AccountsHost &host);

} // namespace grassfield::settings
