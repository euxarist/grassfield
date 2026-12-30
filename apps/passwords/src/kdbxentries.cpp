#include "kdbxentries.h"

#include "passwordlogic.h"

#include <QCryptographicHash>
#include <QSet>

#include <algorithm>
#include <functional>

namespace passwords::kdbx {

namespace {

using L = QLatin1StringView;

const QString kTrue = QStringLiteral("True"), kFalse = QStringLiteral("False");
// What a login is, in the fields of its entry.
constexpr L kLogin[] = {kUrl, kUser, kPassword, kProfile};

bool isNone(const QString &uuid)
{
    const QByteArray bytes = QByteArray::fromBase64(uuid.toLatin1());
    return std::all_of(bytes.cbegin(), bytes.cend(), [](char c) { return c == 0; });
}

QString newUuid()
{
    QByteArray bytes(16, '\0');
    systemRandom(bytes.data(), size_t(bytes.size()));
    return QString::fromLatin1(bytes.toBase64());
}

Node *metaOf(const File &file)
{
    return file.root->child(L("Meta"));
}

Node *contentOf(const File &file)
{
    return file.root->child(L("Root"));
}

Node *topOf(const File &file)
{
    const Node *content = contentOf(file);
    return content ? content->child(L("Group")) : nullptr;
}

Node *timesOf(Node &node)
{
    Node *times = node.child(L("Times"));
    return times ? times : node.add(QStringLiteral("Times"));
}

qint64 dateOf(const Node &node, L name)
{
    const Node *times = node.child(L("Times"));
    return times ? readDate(times->value(name)) : 0;
}

Node *stringOf(const Node &entry, L key)
{
    for (const auto &child : entry.children) {
        if (child->name == L("String") && child->value(L("Key")) == key)
            return child.get();
    }
    return nullptr;
}

// Where an entry goes: before the groups inside, as the programs that write this format do.
int firstGroup(const Node &group)
{
    const auto first = std::find_if(group.children.cbegin(), group.children.cend(), [](const auto &child) { return child->name == L("Group"); });
    return int(first - group.children.cbegin());
}

void drop(Node &parent, const Node *child)
{
    const auto it = std::find_if(parent.children.begin(), parent.children.end(), [&](const auto &one) { return one.get() == child; });
    if (it != parent.children.end())
        parent.children.erase(it);
}

std::unique_ptr<Node> takeOut(Node &parent, const Node *child)
{
    const auto it = std::find_if(parent.children.begin(), parent.children.end(), [&](const auto &one) { return one.get() == child; });
    std::unique_ptr<Node> out;
    if (it != parent.children.end()) {
        out = std::move(*it);
        parent.children.erase(it);
    }
    return out;
}

// Each group with the one it is in (nullptr for the first), from the top.
void eachGroup(Node *group, Node *parent, const std::function<void(Node *, Node *)> &what)
{
    what(group, parent);
    for (const auto &child : group->children) {
        if (child->name == L("Group"))
            eachGroup(child.get(), group, what);
    }
}

// The group that is the recycle bin; nullptr when there is none.
Node *binThere(const File &file)
{
    const Node *meta = metaOf(file);
    const QString uuid = meta ? meta->value(L("RecycleBinUUID")) : QString();
    Node *bin = nullptr;
    if (Node *top = topOf(file); top && !isNone(uuid)) {
        eachGroup(top, nullptr, [&](Node *group, Node *) {
            if (group->value(L("UUID")) == uuid)
                bin = group;
        });
    }
    return bin;
}

// The bin of the file, made when the file wants one and has none; nullptr when it wants none.
Node *binOf(File &file, qint64 now)
{
    Node *meta = metaOf(file), *top = topOf(file);
    if (!meta || !top || meta->value(L("RecycleBinEnabled")).compare(kTrue, Qt::CaseInsensitive) != 0)
        return nullptr;
    Node *bin = binThere(file);
    if (bin)
        return bin;
    bin = top->add(QStringLiteral("Group"));
    const QString id = newUuid(), date = writeDate(now);
    bin->add(QStringLiteral("UUID"), id);
    // (the name KeePass gives it, in English in every file)
    bin->add(QStringLiteral("Name"), QStringLiteral("Recycle Bin"));
    bin->add(QStringLiteral("Notes"));
    bin->add(QStringLiteral("IconID"), QStringLiteral("43"));
    Node *times = timesOf(*bin);
    for (const char *name : {"LastModificationTime", "CreationTime", "LastAccessTime", "ExpiryTime", "LocationChanged"})
        times->add(QString::fromLatin1(name), date);
    times->add(QStringLiteral("Expires"), kFalse);
    times->add(QStringLiteral("UsageCount"), QStringLiteral("0"));
    bin->add(QStringLiteral("IsExpanded"), kFalse);
    bin->add(QStringLiteral("DefaultAutoTypeSequence"));
    bin->add(QStringLiteral("EnableAutoType"), kFalse);
    bin->add(QStringLiteral("EnableSearching"), kFalse);
    bin->add(QStringLiteral("LastTopVisibleEntry"), QString::fromLatin1(QByteArray(16, '\0').toBase64()));
    meta->set(L("RecycleBinUUID"), id);
    meta->set(L("RecycleBinChanged"), date);
    return bin;
}

// The same content, whatever the dates and the history say.
bool alike(const Node &a, const Node &b)
{
    const auto parts = [](const Node &node) {
        QList<const Node *> out;
        for (const auto &child : node.children) {
            if (child->name != L("Times") && child->name != L("History"))
                out.append(child.get());
        }
        return out;
    };
    const QList<const Node *> one = parts(a), other = parts(b);
    return std::equal(one.cbegin(), one.cend(), other.cbegin(), other.cend(), [](const Node *x, const Node *y) { return same(*x, *y); });
}

// By what they say: how much, then the texts. (The number that an attachment has in its file says nothing.)
int order(const Node &a, const Node &b)
{
    const auto by = [](const auto &x, const auto &y) { return x < y ? -1 : y < x ? 1 : 0; };
    if (const int one = by(a.children.size(), b.children.size()))
        return one;
    if (const int one = by(a.name, b.name))
        return one;
    if (const int one = by(a.text, b.text))
        return one;
    if (const int one = by(a.secret, b.secret))
        return one;
    for (size_t i = 0; i < a.children.size(); ++i) {
        const bool dates = a.children[i]->name == L("Times") || a.children[i]->name == L("History") || a.children[i]->name == L("UUID");
        if (const int one = dates ? by(a.children[i]->name, b.children[i]->name) : order(*a.children[i], *b.children[i]))
            return one;
    }
    return 0;
}

// What an entry says and said, in the history of another one for the same login. True: something of it was not known there.
bool inherit(File &file, Node &into, const Node &entry)
{
    bool brought = false;
    const auto bring = [&](std::unique_ptr<Node> one) {
        // (a version has the number of its entry)
        one->set(L("UUID"), into.value(L("UUID")));
        brought = (!holds(into, field(*one, kPassword)) && remember(file, into, std::move(one))) || brought;
    };
    bring(version(entry));
    if (const Node *history = entry.child(L("History"))) {
        for (const auto &one : history->children)
            bring(one->clone());
    }
    return brought;
}

// Whose password it is; "" when it has none.
QString loginOf(const Node &entry)
{
    const QString site = siteOf(QString::fromUtf8(field(entry, kUrl)));
    return site.isEmpty() || field(entry, kPassword).isEmpty() ? QString() : site + QLatin1Char('\n') + QString::fromUtf8(field(entry, kUser)) + QLatin1Char('\n') + QString::fromUtf8(field(entry, kProfile));
}

// The attachments of a node that comes from another file, given the numbers they have in this one.
class Attachments
{
public:
    Attachments(File &into, const File &from)
        : m_into(into)
        , m_from(from)
    {
        for (size_t i = 0; i < into.binaries.size(); ++i)
            m_known.insert(mark(into.binaries[i]), int(i));
    }
    std::unique_ptr<Node> bring(const Node &node)
    {
        std::unique_ptr<Node> out = node.clone();
        renumber(*out);
        return out;
    }

private:
    static QByteArray mark(const Binary &one) { return QCryptographicHash::hash(one.data, QCryptographicHash::Sha256) + char(one.flags); }
    void renumber(Node &node)
    {
        for (size_t i = 0; i < node.children.size();) {
            Node &child = *node.children[i];
            Node *value = child.name == L("Binary") ? child.child(L("Value")) : nullptr;
            if (!value) {
                renumber(child);
                ++i;
                continue;
            }
            bool found = true;
            for (auto &[name, text] : value->attributes) {
                if (name != L("Ref"))
                    continue;
                const int number = text.toInt(&found);
                found = found && number >= 0 && size_t(number) < m_from.binaries.size();
                if (found)
                    text = QString::number(numberOf(m_from.binaries[size_t(number)]));
            }
            // (a number that names nothing there would name something else here)
            if (found)
                ++i;
            else
                node.children.erase(node.children.begin() + long(i));
        }
    }
    int numberOf(const Binary &one)
    {
        const QByteArray key = mark(one);
        const auto it = m_known.constFind(key);
        if (it != m_known.constEnd())
            return *it;
        m_into.binaries.push_back(one);
        return *m_known.insert(key, int(m_into.binaries.size()) - 1);
    }

    File &m_into;
    const File &m_from;
    QHash<QByteArray, int> m_known;
};

} // namespace

QList<Place> places(const File &file)
{
    QList<Place> out;
    Node *top = topOf(file);
    if (!top)
        return out;
    const Node *meta = metaOf(file);
    const auto named = [meta](L name) {
        const QString uuid = meta ? meta->value(name) : QString();
        return isNone(uuid) ? QString() : uuid;
    };
    const QString bin = named(L("RecycleBinUUID")), templates = named(L("EntryTemplatesGroup"));
    QHash<const Node *, QPair<bool, bool>> groups;
    eachGroup(top, nullptr, [&](Node *group, Node *parent) {
        const QString uuid = group->value(L("UUID"));
        const auto above = groups.value(parent, {false, true});
        const bool binned = above.first || (!bin.isEmpty() && uuid == bin), usable = above.second && (templates.isEmpty() || uuid != templates);
        groups.insert(group, {binned, usable});
        for (const auto &child : group->children) {
            if (child->name == L("Entry"))
                out.append({child->value(L("UUID")), child.get(), group, binned, usable && !binned});
        }
    });
    return out;
}

QHash<QString, qint64> gone(const File &file)
{
    QHash<QString, qint64> out;
    const Node *content = contentOf(file), *list = content ? content->child(L("DeletedObjects")) : nullptr;
    if (list) {
        for (const auto &one : list->children) {
            const QString uuid = one->value(L("UUID"));
            out.insert(uuid, std::max(out.value(uuid), readDate(one->value(L("DeletionTime")))));
        }
    }
    for (const Place &place : places(file)) {
        if (place.binned)
            out.insert(place.uuid, std::max<qint64>(1, dateOf(*place.entry, L("LocationChanged"))));
        else
            out.remove(place.uuid); // (it came back: what is there is there)
    }
    return out;
}

QByteArray field(const Node &entry, QLatin1StringView key)
{
    const Node *string = stringOf(entry, key), *value = string ? string->child(L("Value")) : nullptr;
    return !value ? QByteArray() : value->isProtected ? value->secret : value->text.toUtf8();
}

void setField(Node &entry, QLatin1StringView key, const QByteArray &value, bool hide)
{
    Node *string = stringOf(entry, key);
    if (!string) {
        // After the other fields, before the parts that follow them.
        const auto last = std::find_if(entry.children.rbegin(), entry.children.rend(), [](const auto &child) { return child->name == L("String"); });
        auto made = std::make_unique<Node>(QStringLiteral("String"));
        made->add(QStringLiteral("Key"), key);
        string = entry.add(std::move(made), int(entry.children.rend() - last));
    }
    Node *held = string->child(L("Value"));
    if (!held) {
        held = string->add(QStringLiteral("Value"));
        if (hide) {
            held->attributes.append({QStringLiteral("Protected"), kTrue});
            held->isProtected = true;
        }
    }
    wipe(held->secret);
    if (held->isProtected)
        held->secret = QByteArray(value.constData(), value.size());
    else
        held->text = QString::fromUtf8(value);
}

bool writable(const QString &text)
{
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c.isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
            ++i;
            continue;
        }
        if (c.isSurrogate() || c.unicode() >= 0xfffe || (c.unicode() < 0x20 && c != QLatin1Char('\n') && c != QLatin1Char('\r') && c != QLatin1Char('\t')))
            return false;
    }
    return true;
}

qint64 changedAt(const Node &entry)
{
    return dateOf(entry, L("LastModificationTime"));
}

void setChanged(Node &entry, qint64 seconds)
{
    timesOf(entry)->set(L("LastModificationTime"), writeDate(seconds));
}

void setPlaced(Node &entry, qint64 seconds)
{
    timesOf(entry)->set(L("LocationChanged"), writeDate(seconds));
}

void setEdited(Node &entry, qint64 seconds)
{
    setChanged(entry, seconds);
    if (placedAt(entry) >= seconds)
        setPlaced(entry, placedAt(entry) + 1);
}

qint64 placedAt(const Node &entry)
{
    return dateOf(entry, L("LocationChanged"));
}

qint64 newest(const File &file, qint64 until)
{
    // (what a program writes when it only looks, or when an entry is to expire, says nothing of the file's age)
    static const QSet<QString> dates{QStringLiteral("LastModificationTime"), QStringLiteral("LocationChanged"), QStringLiteral("CreationTime"), QStringLiteral("DeletionTime")};
    qint64 out = 0;
    const std::function<void(const Node &)> look = [&](const Node &node) {
        for (const auto &child : node.children) {
            if (dates.contains(child->name)) {
                const qint64 when = readDate(child->text);
                out = when <= until ? std::max(out, when) : out;
            } else {
                look(*child);
            }
        }
    };
    look(*file.root);
    return out;
}

void touch(File &file, qint64 now)
{
    if (Node *top = topOf(file); top && changedAt(*top) < now)
        setChanged(*top, now);
}

std::unique_ptr<Node> version(const Node &entry)
{
    std::unique_ptr<Node> out = entry.clone();
    drop(*out, out->child(L("History")));
    return out;
}

bool remember(File &file, Node &entry, std::unique_ptr<Node> version)
{
    Node *history = entry.child(L("History"));
    if (!history)
        history = entry.add(QStringLiteral("History"));
    const auto known = [&](const auto &one) { return changedAt(*one) == changedAt(*version) && alike(*one, *version); };
    if (std::any_of(history->children.cbegin(), history->children.cend(), known))
        return false;
    // (two of one second in the same order on every device: they lose the same one when there is no more room)
    const auto after = std::find_if(history->children.begin(), history->children.end(), [&](const auto &one) { return compare(*one, *version) > 0; });
    const Node *added = history->children.insert(after, std::move(version))->get();
    const Node *meta = metaOf(file);
    bool ok = false, kept = true;
    const int most = meta ? meta->value(L("HistoryMaxItems")).toInt(&ok) : 0;
    while (ok && most >= 0 && history->children.size() > size_t(most)) {
        kept = kept && history->children.front().get() != added;
        history->children.erase(history->children.begin());
    }
    return kept;
}

bool holds(const Node &entry, const QByteArray &password, qint64 changed)
{
    const Node *history = entry.child(L("History"));
    const auto is = [&](const Node &one) { return (changed == 0 || changedAt(one) == changed) && field(one, kPassword) == password; };
    return is(entry) || (history && std::any_of(history->children.cbegin(), history->children.cend(), [&](const auto &one) { return is(*one); }));
}

bool isOfOneSecond(const Node &entry)
{
    const Node *history = entry.child(L("History"));
    return history && std::any_of(history->children.cbegin(), history->children.cend(), [&](const auto &one) { return changedAt(*one) == changedAt(entry); });
}

// The last thing that is known of it. A program whose clock is behind dates its change before the version that it took the place of, which is in the history: a
// deletion of one from before that one is no deletion of it.
qint64 lastOf(const Node &entry)
{
    qint64 last = std::max(changedAt(entry), placedAt(entry));
    if (const Node *history = entry.child(L("History"))) {
        for (const auto &one : history->children)
            last = std::max(last, changedAt(*one));
    }
    return last;
}

int compare(const Node &a, const Node &b)
{
    const qint64 one = changedAt(a), other = changedAt(b);
    return one != other ? (one < other ? -1 : 1) : order(a, b);
}

Node *addEntry(File &file, qint64 changed)
{
    Node *top = topOf(file);
    if (!top)
        return nullptr;
    auto entry = std::make_unique<Node>(QStringLiteral("Entry"));
    entry->add(QStringLiteral("UUID"), newUuid());
    entry->add(QStringLiteral("IconID"), QStringLiteral("0"));
    for (const char *name : {"ForegroundColor", "BackgroundColor", "OverrideURL", "Tags"})
        entry->add(QString::fromLatin1(name));
    Node *times = timesOf(*entry);
    for (const char *name : {"LastModificationTime", "CreationTime", "LastAccessTime", "ExpiryTime", "LocationChanged"})
        times->add(QString::fromLatin1(name), writeDate(changed));
    times->add(QStringLiteral("Expires"), kFalse);
    times->add(QStringLiteral("UsageCount"), QStringLiteral("0"));
    for (const L key : {kNotes, kPassword, kTitle, kUrl, kUser})
        setField(*entry, key, {}, key == kPassword);
    Node *typing = entry->add(QStringLiteral("AutoType"));
    typing->add(QStringLiteral("Enabled"), kTrue);
    typing->add(QStringLiteral("DataTransferObfuscation"), QStringLiteral("0"));
    entry->add(QStringLiteral("History"));
    return top->add(std::move(entry), firstGroup(*top));
}

Node *putBack(File &file, const QString &uuid, const Place &was, qint64 changed, qint64 placed)
{
    if (was.entry) {
        std::unique_ptr<Node> entry = takeOut(*was.group, was.entry);
        setPlaced(*entry, placed);
        return topOf(file)->add(std::move(entry), firstGroup(*topOf(file)));
    }
    Node *entry = addEntry(file, changed);
    if (entry) {
        entry->set(L("UUID"), uuid);
        setPlaced(*entry, placed);
    }
    return entry;
}

bool isPlain(const Node &entry)
{
    return std::none_of(entry.children.cbegin(), entry.children.cend(), [](const auto &child) {
        if (child->name == L("Binary"))
            return true;
        if (child->name != L("String"))
            return false;
        const QString key = child->value(L("Key"));
        const Node *value = child->child(L("Value"));
        const bool empty = !value || (value->text.isEmpty() && value->secret.isEmpty());
        return !empty && key != kTitle && key != kUser && key != kPassword && key != kUrl && key != kProfile;
    });
}

void removeEntry(File &file, const Place &place, qint64 when)
{
    Deletions deleted;
    removeEntry(file, place, when, &deleted);
    markDeleted(file, deleted);
}

void removeEntry(File &file, const Place &place, qint64 when, Deletions *deleted)
{
    Node *bin = isPlain(*place.entry) ? nullptr : binOf(file, when);
    if (bin) {
        std::unique_ptr<Node> entry = takeOut(*place.group, place.entry);
        setPlaced(*entry, when);
        bin->add(std::move(entry), int(bin->children.size()));
        return;
    }
    drop(*place.group, place.entry);
    deleted->insert(place.uuid, std::max(when, deleted->value(place.uuid)));
}

void markDeleted(File &file, const Deletions &all)
{
    if (all.isEmpty())
        return;
    Node *content = contentOf(file);
    Node *list = content->child(L("DeletedObjects"));
    if (!list)
        list = content->add(QStringLiteral("DeletedObjects"));
    Deletions left = all;
    for (const auto &one : list->children) {
        // (the first one of a number; it may be there twice)
        if (const auto it = left.constFind(one->value(L("UUID"))); it != left.constEnd()) {
            one->set(L("DeletionTime"), writeDate(std::max(*it, readDate(one->value(L("DeletionTime"))))));
            left.erase(it);
        }
    }
    for (auto it = left.cbegin(); it != left.cend(); ++it) {
        Node *one = list->add(QStringLiteral("DeletedObject"));
        one->add(QStringLiteral("UUID"), it.key());
        one->add(QStringLiteral("DeletionTime"), writeDate(*it));
    }
}

void fold(File &file, Node &into, const Place &place, Deletions *deleted)
{
    inherit(file, into, *place.entry);
    const qint64 after = lastOf(*place.entry) + 1;
    drop(*place.group, place.entry);
    deleted->insert(place.uuid, std::max(after, deleted->value(place.uuid)));
}

bool absorb(File &into, const File &from)
{
    Node *top = topOf(into);
    Node *other = topOf(from);
    if (!top || !other)
        return false;
    bool brought = false;
    Attachments attachments(into, from);

    // The icons that entries and groups name, then the groups, from the top: the first one is the first one, whatever its number.
    if (const Node *theirs = metaOf(from) ? metaOf(from)->child(L("CustomIcons")) : nullptr; theirs && metaOf(into)) {
        Node *ours = metaOf(into)->child(L("CustomIcons"));
        if (!ours)
            ours = metaOf(into)->add(QStringLiteral("CustomIcons"));
        QSet<QString> known;
        for (const auto &icon : ours->children)
            known.insert(icon->value(L("UUID")));
        for (const auto &icon : theirs->children) {
            if (!known.contains(icon->value(L("UUID")))) {
                ours->add(icon->clone());
                brought = true;
            }
        }
    }
    QHash<QString, Node *> groups;
    eachGroup(top, nullptr, [&](Node *group, Node *) { groups.insert(group->value(L("UUID")), group); });
    QHash<const Node *, Node *> twin{{other, top}};
    const QHash<QString, qint64> goneHere = gone(into);
    if (changedAt(*other) > changedAt(*top)) {
        touch(into, changedAt(*other));
        brought = true;
    }
    // One recycle bin: each of the two may have made its own.
    Node *binHere = binThere(into);
    const Node *theirBin = binThere(from);
    eachGroup(other, nullptr, [&](Node *group, Node *parent) {
        if (!parent)
            return;
        const QString uuid = group->value(L("UUID"));
        Node *here = groups.value(uuid);
        if (group == theirBin && binHere && binHere != here) {
            twin.insert(group, binHere);
            return;
        }
        if (group == theirBin && !binHere && metaOf(into)) {
            metaOf(into)->set(L("RecycleBinUUID"), uuid);
            brought = true;
        }
        if (!here && group != theirBin && goneHere.value(uuid) >= std::max<qint64>(1, changedAt(*group))) {
            // Deleted here: what is still in it goes to the group above.
            twin.insert(group, twin.value(parent, top));
            return;
        }
        const bool isNew = !here;
        if (isNew)
            here = twin.value(parent, top)->add(QStringLiteral("Group"));
        if (isNew || changedAt(*group) > changedAt(*here)) {
            // Its name, its notes and its settings; not what is in it.
            const auto inside = [](const std::unique_ptr<Node> &child) { return child->name == L("Group") || child->name == L("Entry"); };
            here->children.erase(std::remove_if(here->children.begin(), here->children.end(), [&](const auto &child) { return !inside(child); }), here->children.end());
            int at = 0;
            for (const auto &child : group->children) {
                if (!inside(child))
                    here->add(child->clone(), at++);
            }
            groups.insert(uuid, here);
            brought = true;
        }
        twin.insert(group, here);
    });

    QHash<QString, Place> ours;
    for (const Place &place : places(into))
        ours.insert(place.uuid, place);
    QSet<QString> there;
    std::vector<std::unique_ptr<Node>> left; // what goes, or does not come, because it was deleted
    const QList<Place> all = places(from);
    for (const Place &theirs : all) {
        there.insert(theirs.uuid);
        const std::unique_ptr<Node> entry = attachments.bring(*theirs.entry);
        Node *group = twin.value(theirs.group, top);
        const auto it = ours.find(theirs.uuid);
        if (it == ours.end()) {
            if (goneHere.value(theirs.uuid) > lastOf(*entry)) {
                if (theirs.usable)
                    left.push_back(entry->clone());
                continue;
            }
            // (a copy that names two entries the same: the second one meets the first)
            ours.insert(theirs.uuid, {theirs.uuid, group->add(entry->clone()), group, theirs.binned, theirs.usable});
            brought = true;
            continue;
        }
        Node &here = *it->entry;
        const Node *old = entry->child(L("History"));
        const qint64 placedHere = placedAt(here), placedThere = placedAt(*entry), changedHere = changedAt(here), changedThere = changedAt(*entry);
        const qint64 aliveHere = std::max(changedHere, placedHere), aliveThere = std::max(changedThere, placedThere);
        if (!alike(here, *entry)) {
            const int newer = compare(here, *entry);
            // Two versions of one second: one of them stays, a second later, so that the devices that know the other one see a change.
            const bool same = changedAt(here) == changedAt(*entry) && std::any_of(std::begin(kLogin), std::end(kLogin), [&](L key) { return field(here, key) != field(*entry, key); });
            if (newer < 0) {
                std::unique_ptr<Node> was = version(here), now = version(*entry);
                std::unique_ptr<Node> history = here.child(L("History")) ? takeOut(here, here.child(L("History"))) : std::make_unique<Node>(QStringLiteral("History"));
                here.children = std::move(now->children);
                here.add(std::move(history));
                remember(into, here, std::move(was));
                brought = true;
            } else if (newer > 0) {
                brought = remember(into, here, version(*entry)) || brought;
            }
            if (same && newer != 0) {
                setChanged(here, changedAt(here) + 1);
                brought = true;
            }
        } else if (changedAt(*entry) > changedAt(here)) {
            setChanged(here, changedAt(*entry));
            brought = true;
        }
        if (old) {
            for (const auto &one : old->children)
                brought = remember(into, here, one->clone()) || brought;
        }
        // Where it was put last; in the recycle bin, unless it was changed or put back after, or whoever put it there had an earlier version than the other one.
        const bool moves = it->binned != theirs.binned ? (it->binned ? aliveThere >= placedHere || changedThere > changedHere : placedThere > aliveHere && changedThere >= changedHere) : placedThere > placedHere;
        const qint64 placed = moves ? placedThere : placedHere;
        if (placedAt(here) != placed)
            setPlaced(here, placed);
        if (moves) {
            if (group != it->group)
                group->add(takeOut(*it->group, &here), int(firstGroup(*group)));
            it->group = group;
            it->binned = theirs.binned;
            it->usable = theirs.usable;
            brought = true;
        }
    }
    // What was deleted there, and was neither changed here since nor put back in its place. (What is there is not deleted there, whatever its list says.)
    const Node *list = contentOf(from) ? contentOf(from)->child(L("DeletedObjects")) : nullptr;
    if (list) {
        Deletions deleted;
        for (const auto &one : list->children) {
            const QString uuid = one->value(L("UUID"));
            const qint64 when = readDate(one->value(L("DeletionTime")));
            if (there.contains(uuid))
                continue;
            const auto it = ours.constFind(uuid);
            if (it != ours.constEnd() ? lastOf(*it->entry) < when : !groups.contains(uuid) && (!goneHere.contains(uuid) || goneHere.value(uuid) < when)) {
                if (it != ours.constEnd()) {
                    std::unique_ptr<Node> entry = takeOut(*it->group, it->entry);
                    if (it->usable)
                        left.push_back(std::move(entry));
                    ours.erase(it);
                }
                deleted.insert(uuid, std::max(when, deleted.value(uuid)));
                brought = true;
            }
        }
        markDeleted(into, deleted);
    }
    // Two entries of one login were made one, and the other device had changed the one that went: that password is an older one of the login too.
    QHash<QString, Node *> heirs;
    for (const Place &place : left.empty() ? QList<Place>() : places(into)) {
        const QString login = place.usable ? loginOf(*place.entry) : QString();
        Node *&heir = heirs[login];
        heir = !heir || compare(*heir, *place.entry) < 0 ? place.entry : heir;
    }
    for (const auto &entry : left) {
        const QString login = loginOf(*entry);
        if (Node *heir = login.isEmpty() ? nullptr : heirs.value(login))
            brought = inherit(into, *heir, *entry) || brought;
    }
    return brought;
}

} // namespace passwords::kdbx
