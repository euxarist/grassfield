#include "syncplan.h"

#include "kdbxentries.h"

#include <QSet>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace passwords {

namespace {

// Two logins are one when these are the same.
QString keyOf(const QString &profile, const QString &site, const QString &user)
{
    return profile + QLatin1Char('\n') + site + QLatin1Char('\n') + user;
}

QString keyOf(const Entry &item)
{
    return keyOf(item.profile, siteOf(item.site), item.user);
}

QString keyOf(const FileLogin &login)
{
    return keyOf(login.profile, login.site, login.user);
}

QString text(const kdbx::Node &entry, QLatin1StringView key)
{
    return QString::fromUtf8(kdbx::field(entry, key));
}

} // namespace

std::optional<FileLogin> loginOf(const QString &uuid, kdbx::Node *entry)
{
    FileLogin out{uuid, siteOf(text(*entry, kdbx::kUrl)), text(*entry, kdbx::kUser), text(*entry, kdbx::kProfile), kdbx::changedAt(*entry), entry, kdbx::placedAt(*entry)};
    QString password = text(*entry, kdbx::kPassword);
    // A field that names another entry's ({REF:P@I:…}) means nothing without the program that wrote it.
    const auto refers = [](const QString &text) { return text.contains(QLatin1String("{REF:"), Qt::CaseInsensitive); };
    Entry login;
    const bool usable = !uuid.isEmpty() && !out.site.isEmpty() && !password.isEmpty() && keepable(password, kMaxPassword) && keepableUser(out.user) && keepableUser(out.profile) && !refers(password)
        && !refers(out.user) && entryOf({{}, loginAttributes(out.site, out.user), {}, 0, false}, &login);
    wipe(password);
    return usable ? std::optional(out) : std::nullopt;
}

SyncPlan::SyncPlan(kdbx::File &file, const QList<Entry> &items, const QList<Pair> &pairs, qint64 now, Gone gone, bool older)
    : m_file(file)
    , m_now(now)
{
    QHash<QString, Entry> free; // the items that nothing was said about yet
    QHash<QString, Entry> all;
    // Two items may be one login (two programs that name it with other attributes): the newest one is it.
    QHash<QString, QString> standsFor;
    for (const Entry &item : items) {
        all.insert(item.id, item);
        // (a name that no XML holds stays here)
        if (item.kind != QLatin1String("login") || !kdbx::writable(item.user) || !kdbx::writable(item.profile))
            continue;
        const QString key = keyOf(item), other = m_items.value(key);
        if (other.isEmpty() || free.value(other).changed < item.changed) {
            if (!other.isEmpty()) {
                standsFor.insert(other, item.id);
                free.remove(other);
            }
            free.insert(item.id, item);
            m_items.insert(key, item.id);
        } else {
            standsFor.insert(item.id, other);
        }
    }
    QHash<QString, FileLogin> logins; // the entries, the same
    QSet<QString> there;
    for (const kdbx::Place &place : kdbx::places(file)) {
        if (!place.binned)
            there.insert(place.uuid);
        if (!place.usable)
            continue;
        if (const auto login = loginOf(place.uuid, place.entry))
            logins.insert(place.uuid, *login);
    }
    const QHash<QString, qint64> goneThere = kdbx::gone(file);

    // The item of a pair is the one it was made with, or it has the name of the entry, which makes them one login whatever its number was.
    const auto itself = [&](const Pair &pair) {
        const auto item = all.constFind(pair.item);
        const auto login = logins.constFind(pair.uuid);
        return item != all.constEnd() && ((pair.itemMade > 0 && item->made == pair.itemMade) || (login != logins.constEnd() && keyOf(*item) == keyOf(*login)));
    };

    QList<Pair> fromFile, fromVault;
    int left = 0; // of the pairs, in the Vault
    bool fileAsked = false, vaultAsked = false;
    for (Pair pair : pairs) {
        const bool same = itself(pair), asked = std::exchange(pair.asked, false);
        left += same;
        if (same && standsFor.contains(pair.item)) {
            while (standsFor.contains(pair.item))
                pair.item = standsFor.value(pair.item);
            pair.itemChanged = 0;
            if (!free.contains(pair.item))
                continue; // (it met another entry)
        }
        const bool item = same && free.contains(pair.item), login = logins.contains(pair.uuid);
        if (item)
            pair.itemMade = free.value(pair.item).made;
        if (login)
            pair.entryPlaced = logins.value(pair.uuid).placed;
        if (item && login) {
            const Meeting meeting{free.take(pair.item), logins.take(pair.uuid)};
            const bool itemMoved = meeting.item.changed != pair.itemChanged, entryMoved = meeting.login.changed != pair.entryChanged;
            if (itemMoved || entryMoved)
                m_meetings.append({meeting.item, meeting.login, itemMoved, entryMoved, pair.entryChanged});
            else
                settled.append(pair);
        } else if (item && there.contains(pair.uuid)) {
            // Its entry has no address or no password any more: neither side follows.
            settled.append(pair);
            free.remove(pair.item);
        } else if (item) {
            // Deleted there, and the login did not change here since. An entry that is only missing (an older copy of the file came back) was not deleted, and
            // one that was seen there after its deletion had been taken back.
            if (!older && goneThere.contains(pair.uuid) && goneThere.value(pair.uuid) >= pair.entryPlaced && free.value(pair.item).changed == pair.itemChanged) {
                fromFile.append(pair);
                fileAsked = fileAsked || asked;
            }
        } else if (login) {
            // (deleted, then saved again: the same name has another item, which the entry meets below)
            if (logins.value(pair.uuid).changed == pair.entryChanged && !m_items.contains(keyOf(logins.value(pair.uuid)))) {
                fromVault.append(pair);
                vaultAsked = vaultAsked || asked;
            }
        }
    }

    // Most of them at once is more often a Vault that was made again, or a file that went wrong, than a wish. A question that waits still waits when
    // other logins came meanwhile.
    const auto many = [&](const QList<Pair> &list) { return list.size() > kMany && list.size() * 2 > pairs.size(); };
    if (gone == Gone::Ask && !fromFile.isEmpty() && (fileAsked || many(fromFile))) {
        goneFromFile = int(fromFile.size());
        for (Pair &pair : fromFile) {
            pair.asked = true;
            settled.append(pair);
            free.remove(pair.item);
        }
    } else if (gone != Gone::Restore) {
        for (const Pair &pair : std::as_const(fromFile)) {
            // The same site and user may have another entry there: the item goes to it.
            const QString key = keyOf(free.value(pair.item));
            if (std::none_of(logins.cbegin(), logins.cend(), [&](const FileLogin &login) { return keyOf(login) == key; }))
                m_leaveVault.append(free.take(pair.item));
        }
    }
    // (nothing that was known is in the Vault: it is another one, however few they were)
    if (gone == Gone::Ask && !fromVault.isEmpty() && (vaultAsked || left == 0 || many(fromVault))) {
        goneFromVault = int(fromVault.size());
        for (Pair &pair : fromVault) {
            pair.asked = true;
            settled.append(pair);
            logins.remove(pair.uuid);
        }
    } else if (gone != Gone::Restore) {
        for (const Pair &pair : std::as_const(fromVault)) {
            m_leaveFile.append(pair.uuid);
            logins.remove(pair.uuid);
        }
    }

    // Those that never met: the same site and user is the same login. Of several entries of the file, the newest one.
    QList<FileLogin> rest = logins.values();
    std::sort(rest.begin(), rest.end(), [](const FileLogin &a, const FileLogin &b) { return a.changed != b.changed ? a.changed > b.changed : a.uuid < b.uuid; });
    QSet<QString> taken;
    for (const FileLogin &login : std::as_const(rest)) {
        const QString key = keyOf(login), item = m_items.value(key);
        if (taken.contains(key))
            continue;
        taken.insert(key);
        if (free.contains(item))
            m_meetings.append({free.take(item), login, true, true});
        else if (item.isEmpty())
            m_others.append(login);
    }
    m_new = free.values();
}

SyncPlan::~SyncPlan()
{
    for (Write &write : writes)
        wipe(write.secret);
}

QStringList SyncPlan::needed() const
{
    QStringList out;
    for (const Meeting &meeting : m_meetings)
        out.append(meeting.item.id);
    for (const Entry &item : m_new)
        out.append(item.id);
    return out;
}

void SyncPlan::run(const QHash<QString, QByteArray> &secrets)
{
    for (const Meeting &meeting : std::as_const(m_meetings)) {
        const auto secret = secrets.constFind(meeting.item.id);
        // (it went away while the passwords were read)
        if (secret == secrets.constEnd())
            continue;
        const Entry &item = meeting.item;
        const FileLogin &login = meeting.login;
        const bool newer = item.changed > login.changed;
        if (*secret == kdbx::field(*login.entry, kdbx::kPassword) && keyOf(item) == keyOf(login))
            settled.append({login.uuid, item.id, item.changed, login.changed, item.made, login.placed});
        // An entry that is older than it was: a copy of the file from before came back, and is no change that somebody made.
        else if (login.changed < meeting.known || (meeting.itemMoved && (!meeting.entryMoved || newer)))
            send(meeting, *secret);
        else
            receive(meeting, *secret, meeting.itemMoved);
    }
    for (const Entry &item : std::as_const(m_new)) {
        const auto secret = secrets.constFind(item.id);
        // (what no browser would fill from the file stays here: an empty password, one on two lines)
        if (secret == secrets.constEnd() || secret->isEmpty() || !kdbx::writable(QString::fromUtf8(*secret)))
            continue;
        const qint64 when = item.changed > 0 ? item.changed : m_now;
        kdbx::Node *entry = kdbx::addEntry(m_file, when, m_now);
        if (!entry)
            continue;
        kdbx::setField(*entry, kdbx::kTitle, QUrl(item.site).host().toUtf8());
        kdbx::setField(*entry, kdbx::kUrl, item.site.toUtf8());
        kdbx::setField(*entry, kdbx::kUser, item.user.toUtf8());
        kdbx::setField(*entry, kdbx::kPassword, *secret, true);
        if (!item.profile.isEmpty())
            kdbx::setField(*entry, kdbx::kProfile, item.profile.toUtf8());
        waiting.append({entry->value(QLatin1StringView("UUID")), item.id, item.changed, when, item.made, m_now});
        fileChanged = true;
        ++sent;
    }
    for (const FileLogin &login : std::as_const(m_others)) {
        Attributes attributes = loginAttributes(login.site, login.user);
        attributes.insert(QStringLiteral("profile"), login.profile);
        writes.append({login.uuid, {}, 0, attributes, kdbx::field(*login.entry, kdbx::kPassword), false, login.changed, login.placed});
        ++received;
    }
    for (const Entry &item : std::as_const(m_leaveVault)) {
        writes.append({{}, item.id, item.changed, {}, {}, false, 0, 0});
        ++removed;
    }
    for (const kdbx::Place &place : kdbx::places(m_file)) {
        if (m_leaveFile.contains(place.uuid)) {
            kdbx::removeEntry(m_file, place, m_now);
            fileChanged = true;
            ++removed;
        }
    }
}

void SyncPlan::send(const Meeting &meeting, const QByteArray &secret)
{
    const Entry &item = meeting.item;
    kdbx::Node &entry = *meeting.login.entry;
    kdbx::remember(m_file, entry, kdbx::version(entry));
    kdbx::setField(entry, kdbx::kPassword, secret, true);
    if (item.user != meeting.login.user)
        kdbx::setField(entry, kdbx::kUser, item.user.toUtf8());
    if (siteOf(item.site) != meeting.login.site)
        kdbx::setField(entry, kdbx::kUrl, item.site.toUtf8());
    if (item.profile != meeting.login.profile)
        kdbx::setField(entry, kdbx::kProfile, item.profile.toUtf8());
    // Later than the version it replaces, whatever this computer's clock says: the other programs keep the later one.
    const qint64 when = std::max({item.changed, meeting.login.changed + 1, meeting.known});
    kdbx::setChanged(entry, when);
    waiting.append({meeting.login.uuid, item.id, item.changed, when, item.made, meeting.login.placed});
    fileChanged = true;
    ++sent;
}

void SyncPlan::receive(const Meeting &meeting, const QByteArray &secret, bool both)
{
    const Entry &item = meeting.item;
    const FileLogin &login = meeting.login;
    const bool same = keyOf(item) == keyOf(login);
    // Another login is there already under that name: neither side is written over.
    if (!same && m_items.contains(keyOf(login)))
        return;
    if (both) {
        // Both changed, and the file's is the newer one: the Vault's goes to the history of the entry.
        std::unique_ptr<kdbx::Node> older = kdbx::version(*login.entry);
        kdbx::setField(*older, kdbx::kPassword, secret, true);
        kdbx::setField(*older, kdbx::kUser, item.user.toUtf8());
        kdbx::setChanged(*older, item.changed);
        kdbx::remember(m_file, *login.entry, std::move(older));
        fileChanged = true;
    }
    Attributes attributes;
    if (!same) {
        // Another name is another item for the Secret Service; what else this one says goes with it.
        attributes = item.attributes;
        attributes.insert(QStringLiteral("site"), login.site);
        attributes.insert(QStringLiteral("user"), login.user);
        attributes.insert(QStringLiteral("profile"), login.profile);
    }
    writes.append({login.uuid, item.id, item.changed, attributes, kdbx::field(*login.entry, kdbx::kPassword), both, login.changed, login.placed});
    ++received;
}

} // namespace passwords
