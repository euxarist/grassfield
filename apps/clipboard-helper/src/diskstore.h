// The clipboard stores on disk (ADR-0034 §5): $XDG_STATE_HOME/grassfield/clipboard/pinned (always) and .../history (opt-in).
// Each is a directory (0700) holding index.json and one <id>.item per item (0600). Read only with bounds: the directory and
// every file must belong to the user, not be links, have exactly these modes and sizes. Files are written atomically (QSaveFile)
// and explicitly 0600 whatever the umask.
//
// What load() does with what breaks a rule depends on the store (Broken):
// - Delete (the history store, which is a copy with a retention): a directory or an index that breaks a rule makes the whole
//   store deleted, an item file that does only that item.
// - SetAside (the pinned items, which the person chose to keep: ST-A01): nothing is erased. The user's own directory, index or
//   item file with another mode is given its mode back and read, unless the group or the others could have written the file. What
//   still cannot be read (a directory of another owner or that is not one, an index that is missing with items left, too large,
//   not the format or of a version before 1, an item file that does not decode) is moved beside the store, unread, as
//   "<store>.unreadable-<UTC date>": the whole store, or a directory of that name holding the item files alone. A clear of the
//   pinned items deletes these too (deleteSetAside).
#pragma once

#include "cliplogic.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <functional>
#include <limits>

class DiskStore
{
public:
    enum class Broken { Delete, SetAside };
    explicit DiskStore(const QString &dir, Broken broken = Broken::Delete);

    enum class Status { Empty, Loaded, Deleted, Newer, SetAside };
    struct Loaded {
        Status status = Status::Empty;
        QList<ClipLogic::Item> items;
        int dropped = 0; // item files that broke a rule (deleted, or set aside in `aside`)
        int orphans = 0; // the store's files the index does not name (deleted)
        // Broken::SetAside: where the store (Status::SetAside) or the dropped item files went. Empty with Status::SetAside:
        // it could not be moved and was left where it is (readOnly()).
        QString aside;
    };
    Loaded load();

    // Writes the item's file (if absent) and the index of `items` (the store's whole content). False on any failure.
    bool save(const ClipLogic::Item &item, const QList<ClipLogic::Item> &items);
    bool saveIndex(const QList<ClipLogic::Item> &items);
    bool removeItem(const QByteArray &id, const QList<ClipLogic::Item> &items);
    // The item's file alone (written again when `rewrite`, else only if absent) / removed alone: the caller writes the index once
    // for a whole change (the history's: a copy and the items it pushes out, the switch turned on with 100 items), not once per
    // file. A file the index does not name yet is an orphan if the helper ends before: deleted at the next load.
    bool saveItemFile(const ClipLogic::Item &item, bool rewrite = false);
    bool removeItemFile(const QByteArray &id);
    // Deletes the store's own files (index.json, *.item and their temporary files) and the directory; never follows a link.
    void deleteAll();
    // The clear the person asked for: it is carried out in a run that may not write the store too (readOnly), or the items would be there
    // again at the next start while the clear is recorded as done (never fewer deletions than asked, ADR-0034 §6).
    // True when no file of the store is left: only then is the clear recorded as done.
    bool deleteAsked();
    // Deletes what load() set aside for this store at or before `notAfterMs` (ms since the epoch; by default all of it): the
    // person's clear of the pinned items covers the items that could not be read too.
    void deleteSetAside(qint64 notAfterMs = std::numeric_limits<qint64>::max());
    bool readOnly() const { return m_readOnly; }
    QString dir() const { return m_dir; }

    // The clears last carried out (ClipLogic::clearAction): <stateDir>/clears, "GFCLEARS1 <history ms> <pinned ms>\n", 0600, read
    // with the stores' rules (the user's regular file, not a link, that mode, a few bytes). `known` is false when it is missing
    // or breaks a rule (such a file is deleted).
    struct Clears {
        qint64 history = 0;
        qint64 pinned = 0;
        bool known = false;
    };
    static Clears readClears(const QString &stateDir);
    static bool writeClears(const QString &stateDir, const Clears &clears);

    // Item files (exposed for tests).
    static QByteArray encodeItem(const ClipLogic::Item &item);
    static bool decodeItem(const QByteArray &bytes, ClipLogic::Kind kind, ClipLogic::Item *item);
    static bool validId(const QByteArray &id);
    static constexpr qint64 kMaxIndexBytes = 1024 * 1024;
    static constexpr qint64 kMaxItemBytes = ClipLogic::kImageCap + 4096;

private:
    bool ensureDir();
    bool writeFile(const QString &name, const QByteArray &bytes);
    Loaded refuse();
    QString setAside() const;
    QString claimAside(const std::function<bool(const QByteArray &)> &claim) const;
    QString m_dir;
    Broken m_broken;
    bool m_readOnly = false; // an index of a newer version, or a store that could not be opened: left as it is, never written
};
