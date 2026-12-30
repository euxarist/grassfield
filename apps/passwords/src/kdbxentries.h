// What the XML of a KeePass file means (docs/specs/passwords.md section "The file"; ADR-0120): the entries and their fields, the dates, the history,
// what was deleted, the recycle bin, and a copy of the same file brought into another. Everything that has no name here is left as it is.
#pragma once

#include "kdbx.h"

#include <QHash>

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
// The entries that were deleted, and when; those of the recycle bin with the time they went there.
QHash<QString, qint64> gone(const File &file);

// A field of an entry, in UTF-8; empty when there is none.
QByteArray field(const Node &entry, QLatin1StringView key);
// Hidden in the file when the field is new and `hide` says so, or when it was hidden.
void setField(Node &entry, QLatin1StringView key, const QByteArray &value, bool hide = false);
// It fits the XML: no character that no document can hold.
bool writable(const QString &text);

qint64 changedAt(const Node &entry);
void setChanged(Node &entry, qint64 seconds);
// When it was put in the group it is in: made there, moved there, or taken back from the recycle bin.
qint64 placedAt(const Node &entry);
// The latest date of what was made, changed, moved or deleted in the file; what is dated after `until` is a clock that is wrong, and is set aside.
qint64 newest(const File &file, qint64 until);

// A copy of the entry as it is, without its own history.
std::unique_ptr<Node> version(const Node &entry);
// One more version in the history, at its place by date; the oldest goes past the number the file asks for. Nothing when it is there already.
void remember(File &file, Node &entry, std::unique_ptr<Node> version);

// In the first group; nullptr when the file has none. `placed`: when it comes there, if that is not its own date.
Node *addEntry(File &file, qint64 changed, qint64 placed = 0);
// To the recycle bin when it holds more than a login (notes, other fields, attachments) and the file has a bin; else it goes, and the file says so.
void removeEntry(File &file, const Place &place, qint64 now);

// Another copy of the same file, whose changes are brought into this one: for each entry the newer version is the entry and the older one is in its
// history; what one of them deleted goes, unless the other changed it after. True: something was brought.
bool absorb(File &into, const File &from);

} // namespace passwords::kdbx
