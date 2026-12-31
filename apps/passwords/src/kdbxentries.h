// What the XML of a KeePass file means (docs/specs/passwords.md section "The file"; ADR-0120): the entries and their fields, the dates, the history,
// what was deleted, the recycle bin, and a copy of the same file brought into another. Everything that has no name here is left as it is.
#pragma once

#include "kdbx.h"

#include <QHash>
#include <QMap>

namespace passwords::kdbx {

inline constexpr QLatin1StringView kTitle{"Title"}, kUser{"UserName"}, kPassword{"Password"}, kUrl{"URL"}, kNotes{"Notes"};
// The browser's profile of a login that is not of the main one: a field of ours, which the other programs keep.
inline constexpr QLatin1StringView kProfile{"Grassfield profile"};

struct Place
{
    QString uuid; // as the file writes it (base64)
    Node *entry = nullptr;
    Node *group = nullptr;
    // In the recycle bin, or among the templates: nothing fills it.
    bool binned = false;
    bool usable = true;
};
QList<Place> places(const File &file);
// The entries that were deleted, and when: what was changed or put back at that date or after it is not. Those of the recycle bin with the date they went
// there.
QHash<QString, qint64> gone(const File &file);

// A field of an entry, in UTF-8; empty when there is none.
QByteArray field(const Node &entry, QLatin1StringView key);
// Hidden in the file when the field is new and `hide` says so, or when it was hidden.
void setField(Node &entry, QLatin1StringView key, const QByteArray &value, bool hide = false);
// It fits the XML: no character that no document can hold.
bool writable(const QString &text);

qint64 changedAt(const Node &entry);
void setChanged(Node &entry, qint64 seconds);
void setPlaced(Node &entry, qint64 seconds);
// It says something else since `seconds`. A deletion is dated just after the later of the two dates of the entry that it knew: what is new here is after both.
void setEdited(Node &entry, qint64 seconds);
// When it was put in the group it is in: made there, moved there, or taken back from the recycle bin.
qint64 placedAt(const Node &entry);
qint64 lastOf(const Node &entry); // of the two, and of what its history has
// The latest date of what was made, changed, moved or deleted in the file; what is dated after `until` is a clock that is wrong, and is set aside.
qint64 newest(const File &file, qint64 until);

// The file is of now, whatever the dates of its entries say (one that goes leaves the date of what it was, not of when it went).
// Never an earlier date than the one it has: a device that saw that one would take the file for one from before.
void touch(File &file, qint64 now);

// A copy of the entry as it is, without its own history.
std::unique_ptr<Node> version(const Node &entry);
// One more version in the history, at its place by date; the oldest goes past the number the file asks for. False when nothing changed: it is there
// already, or older than all that the history has room for.
bool remember(File &file, Node &entry, std::unique_ptr<Node> version);
// The entry has this password, or had it: it is in its history. `changed`: in the version of that date only.
bool holds(const Node &entry, const QByteArray &password, qint64 changed = 0);
// It was changed twice in one second: its date does not say which of the two it is.
bool isOfOneSecond(const Node &entry);
// Which one of two entries stays when nothing else tells them apart: the later one, then the one that says more, then the one that comes first by
// what it says. The same answer on every device, whichever of the two it had: < 0 when `b` stays, 0 when they say the same.
int compare(const Node &a, const Node &b);

// In the first group; nullptr when the file has none.
Node *addEntry(File &file, qint64 changed);
// An entry that is known and is missing (`was` has none), or that is in the recycle bin: there again under its own number. `placed`: later than what says that
// it went. nullptr when the file has no group.
Node *putBack(File &file, const QString &uuid, const Place &was, qint64 changed, qint64 placed);
// To the recycle bin when it holds more than a login (notes, other fields, attachments) and the file has a bin; else it goes, and the file says so.
// `when`: just after the version that is meant, so that one that another device changed since stays. (KeePassDX takes only a later date than the entry's
// for a deletion.) `deleted`: for many of them, what markDeleted() is to be told at the end.
using Deletions = QMap<QString, qint64>;
void removeEntry(File &file, const Place &place, qint64 when);
void removeEntry(File &file, const Place &place, qint64 when, Deletions *deleted);
// Entries that are not there: so that no copy brings them back.
void markDeleted(File &file, const Deletions &all);
// Two entries for one login, the second one with nothing but it: what it says and what it said are in the history of the first one, and it goes.
void fold(File &file, Node &into, const Place &place, Deletions *deleted);
bool isPlain(const Node &entry);

// Another copy of the same file, whose changes are brought into this one: for each entry the newer version is the entry and the older one is in its
// history; what one of them deleted goes, unless the other changed it, or put it back, after. The result is the same whichever of the two is brought
// into the other one, and nothing changes a second time (docs/specs/passwords.md, "The same everywhere"). True: something was brought.
bool absorb(File &into, const File &from);

} // namespace passwords::kdbx
