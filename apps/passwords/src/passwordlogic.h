// The rules of Grassfield Passwords that need no Vault and no window (docs/specs/passwords.md; ADR-0114): which items of the Vault are listed, the
// address a login is kept under, how easy a password is to guess, and the generator.
#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>

#include <functional>

namespace passwords {

using Attributes = QMap<QString, QString>;

// An item of the Vault without its password, as the Secret Service gives it.
struct Item
{
    QString id; // its object path
    Attributes attributes;
    QString label;
    qint64 changed = 0; // seconds since 1970
    bool locked = false;
    qint64 made = 0; // the same; 0 when the Vault does not say
};

// An item this app lists. `kind` is open: "login" (a website's, the one Sanaga fills), "network" (a network place's, read and delete only) and "code" (what makes
// the one-time codes of an account, ADR-0125).
struct Entry
{
    QString id;
    QString kind;
    QString site; // a login: "https://host[:port]"; a network place: "smb://host"; a code: that of its login, "" for one that never had any
    QString user;
    QString issuer; // a code without a site: what the site calls itself
    QString profile; // the browser's profile, "" for the main one
    Attributes attributes;
    qint64 changed = 0;
    qint64 made = 0;
};

// The searches that find what this app may list, and nothing else.
QList<Attributes> searches();
// The one-time codes: in items of their own, that no search for a login meets (Sanaga's own, the synchronisation's).
Attributes codeSearch();
// False: the item is not this app's to show (Sanaga's own secrets, what is not a website, another program's item).
bool entryOf(const Item &item, Entry *entry);

// "https://host[:port]" as Sanaga keeps a login, from an address as it is typed or as a file gives it ("example.com/login"); "" when it is no website's.
QString siteOf(const QString &text);
// The four attributes of a login of the browser's main profile, and the label Sanaga writes.
Attributes loginAttributes(const QString &site, const QString &user);
QString loginLabel(const Attributes &attributes);
// Those of a one-time code: of a login, or of an account whose password is not here.
Attributes codeAttributes(const QString &profile, const QString &site, const QString &user);
Attributes codeAttributes(const QString &issuer, const QString &account);
QString codeLabel(const Attributes &attributes);
// A password that can be kept: within the bound, on one line, without a control character.
constexpr int kMaxUser = 256;
constexpr int kMaxPassword = 1024;
bool keepable(const QString &text, int most);
// A Vault without a password (Vault::plain) gives it back as it is at the next login: no "\\", which is an escape in its file, and no space at the start.
bool survives(const QString &password);
// A user name: the same, and none of the characters that turn the direction of a text (it is read in the list, before a password is given to a site).
bool keepableUser(const QString &user);
// U+061C, U+200E, U+200F, U+202A to U+202E, U+2066 to U+2069.
bool turnsText(QChar c);

// Few enough guesses: under kEasyBits by the measure of docs/specs/passwords.md section "Easy to guess".
constexpr double kEasyBits = 50;
double guessBits(const QString &password, const QString &user, const QString &site);

// A password of `length` characters from `random` (fills a buffer; false: no random source, and the answer is ""). Every character is drawn
// without bias, and the whole is drawn again until it holds each kind of character and is not easy to guess. Look-alikes (l, I, O, 0, 1) are left out.
constexpr int kMinLength = 12;
constexpr int kMaxLength = 64;
using Random = std::function<bool(void *, size_t)>;
bool systemRandom(void *to, size_t size);
QString generate(int length, bool symbols, const Random &random = systemRandom);
// One that is typed by hand on another device: four groups of five small letters and digits, 99 bits.
QString typable(const Random &random = systemRandom);

// Overwrites a text of ours before it is let go. A copy that Qt, QML or another holder made is out of reach (ADR-0114).
void wipe(QString &text);
void wipe(QByteArray &bytes);

} // namespace passwords
