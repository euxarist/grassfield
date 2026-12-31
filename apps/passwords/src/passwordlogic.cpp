#include "passwordlogic.h"

#include <QUrl>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <sys/random.h>

namespace passwords {

namespace {
const QString kApplication = QStringLiteral("application");
const QString kProfile = QStringLiteral("profile");
const QString kSite = QStringLiteral("site");
const QString kUser = QStringLiteral("user");
const QString kSchema = QStringLiteral("xdg:schema");
const QString kNetwork = QStringLiteral("org.grassfield.NetworkPassword");
const QString kCode = QStringLiteral("org.grassfield.OneTimeCode");
const QString kIssuer = QStringLiteral("issuer");
const QString kAccount = QStringLiteral("account");
// Sanaga keeps the key of its assistant as if it were a login of this site (src/keyring.rs parse_list hides it the same way). Its other
// secrets have a site that is no website's address (sanaga://sync, sanaga-mcp:…), which no login has.
const QString kAssistantSite = QStringLiteral("https://api.anthropic.com");

// The words people use, folded (foldWord): the start of the lists of leaked passwords, English and French.
const char *const kWords[] = {"password", "passe",  "motdepasse", "secret",  "admin",    "administrator", "root",   "login",  "welcome", "bonjour",
                              "bienvenue", "soleil", "doudou",     "chouchou", "loulou",  "iloveyou",      "jetaime", "monkey", "dragon",  "master",
                              "football", "baseball", "sunshine",  "princess", "shadow",  "superman",      "batman",  "michael", "marseille", "france",
                              "summer",   "winter",  "spring",     "autumn",  "hiver",    "printemps",     "automne", "computer", "internet", "hello",
                              "love",     "amour",   "test",       "user",    "guest",    "changeme",      "letmein", "trustno", "starwars", "whatever"};
const char *const kRows[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm", "azertyuiop", "qsdfghjklm", "wxcvbn", "1234567890"};

// Case and the usual swaps set aside, one character for one: "P@ssw0rd" is "password".
QString foldWord(const QString &text)
{
    static const QString from = QStringLiteral("@430$15!7"), to = QStringLiteral("aaeosisit");
    QString out = text;
    for (QChar &c : out) {
        const int at = from.indexOf(c);
        c = at >= 0 ? to.at(at) : c.toLower();
    }
    return out;
}

// `b` comes after `a` by itself: the same, the next or the previous one, or its neighbour on a keyboard.
bool follows(QChar a, QChar b)
{
    if (std::abs(int(a.unicode()) - int(b.unicode())) <= 1)
        return true;
    for (const char *row : kRows) {
        const QString keys = QLatin1String(row);
        const int i = keys.indexOf(a), j = keys.indexOf(b);
        if (i >= 0 && j >= 0 && std::abs(i - j) <= 1)
            return true;
    }
    return false;
}

double poolOf(const QString &password)
{
    bool lower = false, upper = false, digit = false, symbol = false, other = false;
    for (const QChar c : password) {
        const char16_t u = c.unicode();
        if (u > 0x7e)
            other = true;
        else if (u >= 'a' && u <= 'z')
            lower = true;
        else if (u >= 'A' && u <= 'Z')
            upper = true;
        else if (u >= '0' && u <= '9')
            digit = true;
        else
            symbol = true;
    }
    return 26 * lower + 26 * upper + 10 * digit + 33 * symbol + 100 * other;
}
} // namespace

QList<Attributes> searches()
{
    return {{{kApplication, QStringLiteral("sanaga")}}, {{kSchema, kNetwork}}};
}

Attributes codeSearch()
{
    return {{kSchema, kCode}};
}

bool entryOf(const Item &item, Entry *entry)
{
    const Attributes &a = item.attributes;
    Entry e;
    e.id = item.id;
    e.attributes = a;
    e.changed = item.changed;
    e.made = item.made;
    e.user = a.value(kUser);
    if (a.value(kSchema) == kNetwork) {
        // KIO's own words for the place ("smb://user@host", bridges/prompter/src/KioAuth.cpp itemLabel) hold the user: the attributes do not have to.
        e.kind = QStringLiteral("network");
        const QString server = a.value(QStringLiteral("server")), protocol = a.value(QStringLiteral("protocol"));
        e.site = server.isEmpty() || protocol.isEmpty() ? item.label : protocol + QStringLiteral("://") + server;
    } else if (a.value(kSchema) == kCode) {
        e.kind = QStringLiteral("code");
        e.site = a.value(kSite);
        if (e.site.isEmpty()) {
            e.issuer = a.value(kIssuer);
            e.user = a.value(kAccount);
        } else {
            e.profile = a.value(kProfile);
        }
    } else if (a.value(kApplication) == QLatin1String("sanaga")) {
        const QString site = a.value(kSite), origin = siteOf(site);
        const bool web = site.startsWith(QLatin1String("https://"), Qt::CaseInsensitive) || site.startsWith(QLatin1String("http://"), Qt::CaseInsensitive);
        if (!web || origin.isEmpty() || origin == kAssistantSite)
            return false;
        e.kind = QStringLiteral("login");
        e.site = site;
        e.profile = a.value(kProfile);
    } else {
        return false;
    }
    *entry = e;
    return true;
}

QString siteOf(const QString &text)
{
    QString address = text.trimmed();
    if (address.size() > 4096)
        return {};
    if (!address.contains(QLatin1String("://"))) {
        const QString host = address.section(QLatin1Char('/'), 0, 0);
        if (host.contains(QLatin1Char('@')))
            return {};
        if (!host.contains(QLatin1Char('.')) && host.section(QLatin1Char(':'), 0, 0) != QLatin1String("localhost"))
            return {};
        address.prepend(QStringLiteral("https://"));
    }
    const QUrl url(address);
    const QString scheme = url.scheme(), host = url.host(QUrl::FullyEncoded);
    if (!url.isValid() || host.isEmpty() || (scheme != QLatin1String("https") && scheme != QLatin1String("http")))
        return {};
    QUrl origin;
    origin.setScheme(scheme);
    origin.setHost(host.toLower());
    if (url.port() > 0 && url.port() != (scheme == QLatin1String("https") ? 443 : 80))
        origin.setPort(url.port());
    return origin.toString(QUrl::FullyEncoded);
}

Attributes loginAttributes(const QString &site, const QString &user)
{
    return {{kApplication, QStringLiteral("sanaga")}, {kProfile, QStringLiteral("")}, {kSite, site}, {kUser, user}};
}

QString loginLabel(const Attributes &attributes)
{
    return QStringLiteral("Sanaga : %1 (%2)").arg(attributes.value(kSite), attributes.value(kUser));
}

Attributes codeAttributes(const QString &profile, const QString &site, const QString &user)
{
    return {{kSchema, kCode}, {kProfile, profile}, {kSite, site}, {kUser, user}};
}

Attributes codeAttributes(const QString &issuer, const QString &account)
{
    return {{kSchema, kCode}, {kIssuer, issuer}, {kAccount, account}};
}

QString codeLabel(const Attributes &attributes)
{
    const QString site = attributes.value(kSite);
    return QStringLiteral("Grassfield one-time code : %1 (%2)").arg(site.isEmpty() ? attributes.value(kIssuer) : site, attributes.value(site.isEmpty() ? kAccount : kUser));
}

bool keepable(const QString &text, int most)
{
    if (text.size() > most)
        return false;
    for (const QChar c : text) {
        if (c.category() == QChar::Other_Control || c.unicode() == 0x2028 || c.unicode() == 0x2029)
            return false;
    }
    return true;
}

bool survives(const QString &password)
{
    return !password.contains(QLatin1Char('\\')) && !password.startsWith(QLatin1Char(' '));
}

bool turnsText(QChar c)
{
    const char16_t u = c.unicode();
    return u == 0x061c || u == 0x200e || u == 0x200f || (u >= 0x202a && u <= 0x202e) || (u >= 0x2066 && u <= 0x2069);
}

bool keepableUser(const QString &user)
{
    return keepable(user, kMaxUser) && std::none_of(user.cbegin(), user.cend(), &turnsText);
}

double guessBits(const QString &password, const QString &user, const QString &site)
{
    QString text = password, folded = foldWord(password);
    QStringList words{foldWord(user.section(QLatin1Char('@'), 0, 0))};
    words += foldWord(QUrl(site).host()).split(QLatin1Char('.'));
    for (const char *word : kWords)
        words.append(foldWord(QLatin1String(word)));
    // A known word is one step of the guess, whatever its length.
    int steps = 0;
    for (const QString &word : std::as_const(words)) {
        for (int at; word.size() >= 4 && (at = folded.indexOf(word)) >= 0; ++steps) {
            folded.replace(at, word.size(), QString(word.size(), QChar(0)));
            text.replace(at, word.size(), QString(word.size(), QChar(0)));
        }
    }
    QChar before(0);
    for (const QChar typed : std::as_const(text)) {
        const QChar c = typed.toLower();
        if (!c.isNull() && (before.isNull() || !follows(before, c)))
            ++steps;
        before = c;
    }
    wipe(text);
    wipe(folded);
    return steps * std::log2(std::max(1.0, poolOf(password)));
}

bool systemRandom(void *to, size_t size)
{
    auto *bytes = static_cast<char *>(to);
    while (size > 0) {
        const ssize_t got = ::getrandom(bytes, size, 0);
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            return false;
        bytes += got;
        size -= size_t(got);
    }
    return true;
}

namespace {
// One character of `all`, each as likely; 0 when there is no random source.
QChar drawn(const QString &all, const Random &random)
{
    // The bytes from `fair` up would favour the first characters: they are drawn again.
    const int fair = 256 - 256 % int(all.size());
    for (;;) {
        quint8 byte = 0;
        if (!random(&byte, 1))
            return {};
        if (byte < fair)
            return all.at(byte % all.size());
    }
}
} // namespace

QString typable(const Random &random)
{
    const QString all = QStringLiteral("abcdefghjkmnpqrstuvwxyz23456789");
    QString out;
    for (int i = 0; i < 20; ++i) {
        if (i > 0 && i % 5 == 0)
            out.append(QLatin1Char('-'));
        const QChar c = drawn(all, random);
        if (c.isNull())
            return {};
        out.append(c);
    }
    return out;
}

QString generate(int length, bool symbols, const Random &random)
{
    QStringList kinds{QStringLiteral("abcdefghijkmnopqrstuvwxyz"), QStringLiteral("ABCDEFGHJKLMNPQRSTUVWXYZ"), QStringLiteral("23456789")};
    if (symbols)
        kinds.append(QStringLiteral("!#$%&*+-=?@_"));
    const QString all = kinds.join(QString());
    const int size = std::clamp(length, kMinLength, kMaxLength);
    for (;;) {
        QString out;
        while (out.size() < size) {
            const QChar c = drawn(all, random);
            if (c.isNull())
                return {};
            out.append(c);
        }
        const bool complete = std::all_of(kinds.cbegin(), kinds.cend(), [&](const QString &kind) {
            return std::any_of(out.cbegin(), out.cend(), [&](QChar c) { return kind.contains(c); });
        });
        if (complete && guessBits(out, {}, {}) >= kEasyBits)
            return out;
        wipe(out);
    }
}

void wipe(QString &text)
{
    if (text.isDetached())
        text.fill(QChar(0));
    text.clear();
}

void wipe(QByteArray &bytes)
{
    if (bytes.isDetached())
        bytes.fill('\0');
    bytes.clear();
}

} // namespace passwords
