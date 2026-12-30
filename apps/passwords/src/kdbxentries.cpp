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

void markDeleted(File &file, const QString &uuid, qint64 when)
{
    Node *content = contentOf(file);
    Node *list = content->child(L("DeletedObjects"));
    if (!list)
        list = content->add(QStringLiteral("DeletedObjects"));
    Node *one = list->add(QStringLiteral("DeletedObject"));
    one->add(QStringLiteral("UUID"), uuid);
    one->add(QStringLiteral("DeletionTime"), writeDate(when));
}

// The bin of the file, made when the file wants one and has none; nullptr when it wants none.
Node *binOf(File &file, qint64 now)
{
    Node *meta = metaOf(file), *top = topOf(file);
    if (!meta || !top || meta->value(L("RecycleBinEnabled")).compare(kTrue, Qt::CaseInsensitive) != 0)
        return nullptr;
    const QString uuid = meta->value(L("RecycleBinUUID"));
    Node *bin = nullptr;
    if (!isNone(uuid)) {
        eachGroup(top, nullptr, [&](Node *group, Node *) {
            if (group->value(L("UUID")) == uuid)
                bin = group;
        });
    }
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

std::unique_ptr<Node> version(const Node &entry)
{
    std::unique_ptr<Node> out = entry.clone();
    drop(*out, out->child(L("History")));
    return out;
}

void remember(File &file, Node &entry, std::unique_ptr<Node> version)
{
    Node *history = entry.child(L("History"));
    if (!history)
        history = entry.add(QStringLiteral("History"));
    const auto known = [&](const auto &one) { return changedAt(*one) == changedAt(*version) && alike(*one, *version); };
    if (std::any_of(history->children.cbegin(), history->children.cend(), known))
        return;
    const qint64 when = changedAt(*version);
    const auto after = std::find_if(history->children.begin(), history->children.end(), [&](const auto &one) { return changedAt(*one) > when; });
    history->children.insert(after, std::move(version));
    const Node *meta = metaOf(file);
    bool ok = false;
    const int most = meta ? meta->value(L("HistoryMaxItems")).toInt(&ok) : 0;
    while (ok && most >= 0 && history->children.size() > size_t(most))
        history->children.erase(history->children.begin());
}

Node *addEntry(File &file, qint64 changed, qint64 placed)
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
    if (placed > 0)
        times->set(L("LocationChanged"), writeDate(placed));
    times->add(QStringLiteral("Expires"), kFalse);
    times->add(QStringLiteral("UsageCount"), QStringLiteral("0"));
    for (const L key : {kNotes, kPassword, kTitle, kUrl, kUser})
        setField(*entry, key, {}, key == kPassword);
    Node *typing = entry->add(QStringLiteral("AutoType"));
    typing->add(QStringLiteral("Enabled"), kTrue);
    typing->add(QStringLiteral("DataTransferObfuscation"), QStringLiteral("0"));
    entry->add(QStringLiteral("History"));
    // Before the groups inside, as the programs that write this format do.
    const auto first = std::find_if(top->children.cbegin(), top->children.cend(), [](const auto &child) { return child->name == L("Group"); });
    return top->add(std::move(entry), int(first - top->children.cbegin()));
}

void removeEntry(File &file, const Place &place, qint64 now)
{
    const auto more = [](const auto &child) {
        if (child->name == L("Binary"))
            return true;
        if (child->name != L("String"))
            return false;
        const QString key = child->value(L("Key"));
        const Node *value = child->child(L("Value"));
        const bool empty = !value || (value->text.isEmpty() && value->secret.isEmpty());
        return !empty && key != kTitle && key != kUser && key != kPassword && key != kUrl && key != kProfile;
    };
    const auto &children = place.entry->children;
    Node *bin = std::any_of(children.cbegin(), children.cend(), more) ? binOf(file, now) : nullptr;
    if (bin) {
        std::unique_ptr<Node> entry = takeOut(*place.group, place.entry);
        timesOf(*entry)->set(L("LocationChanged"), writeDate(now));
        bin->add(std::move(entry), int(bin->children.size()));
        return;
    }
    drop(*place.group, place.entry);
    markDeleted(file, place.uuid, now);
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
    eachGroup(other, nullptr, [&](Node *group, Node *parent) {
        if (!parent)
            return;
        const QString uuid = group->value(L("UUID"));
        Node *here = groups.value(uuid);
        if (!here && goneHere.value(uuid) >= std::max<qint64>(1, changedAt(*group))) {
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
    for (const Place &theirs : places(from)) {
        const std::unique_ptr<Node> entry = attachments.bring(*theirs.entry);
        Node *group = twin.value(theirs.group, top);
        const auto it = ours.find(theirs.uuid);
        if (it == ours.end()) {
            if (goneHere.value(theirs.uuid) >= std::max({qint64(1), changedAt(*entry), placedAt(*entry)}))
                continue;
            // (a copy that names two entries the same: the second one meets the first)
            ours.insert(theirs.uuid, {theirs.uuid, group->add(entry->clone()), group});
            brought = true;
            continue;
        }
        Node &here = *it->entry;
        const Node *old = entry->child(L("History"));
        const size_t before = here.child(L("History")) ? here.child(L("History"))->children.size() : 0;
        if (!alike(here, *entry)) {
            if (changedAt(*entry) > changedAt(here)) {
                std::unique_ptr<Node> was = version(here), newer = version(*entry);
                std::unique_ptr<Node> history = here.child(L("History")) ? takeOut(here, here.child(L("History"))) : std::make_unique<Node>(QStringLiteral("History"));
                here.children = std::move(newer->children);
                here.add(std::move(history));
                remember(into, here, std::move(was));
            } else {
                remember(into, here, version(*entry));
            }
            brought = true;
        } else if (changedAt(*entry) > changedAt(here)) {
            setChanged(here, changedAt(*entry));
            brought = true;
        }
        if (old) {
            for (const auto &one : old->children)
                remember(into, here, one->clone());
        }
        brought = brought || (here.child(L("History")) ? here.child(L("History"))->children.size() : 0) != before;
        // Moved there after it was moved here.
        if (placedAt(*entry) > placedAt(here) && group != it->group) {
            timesOf(here)->set(L("LocationChanged"), entry->child(L("Times"))->value(L("LocationChanged")));
            group->add(takeOut(*it->group, &here));
            it->group = group;
            brought = true;
        }
    }
    // What was deleted there, and was neither changed here since nor put back in its place.
    QHash<QString, Place> now_;
    for (const Place &place : places(into))
        now_.insert(place.uuid, place);
    const Node *list = contentOf(from) ? contentOf(from)->child(L("DeletedObjects")) : nullptr;
    if (list) {
        for (const auto &one : list->children) {
            const QString uuid = one->value(L("UUID"));
            const qint64 when = readDate(one->value(L("DeletionTime")));
            const auto it = now_.constFind(uuid);
            if (it != now_.constEnd() && std::max(changedAt(*it->entry), placedAt(*it->entry)) <= when) {
                drop(*it->group, it->entry);
                now_.remove(uuid);
                markDeleted(into, uuid, when);
                brought = true;
            } else if (it == now_.constEnd() && !goneHere.contains(uuid) && !groups.contains(uuid)) {
                markDeleted(into, uuid, when);
                brought = true;
            }
        }
    }
    return brought;
}

} // namespace passwords::kdbx
