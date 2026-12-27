// How files that come back reach the home folder (ADR-0104 section 6). restic writes in a hidden folder of its own; from there each item
// goes to its place with a rename. Whatever ends the program, an item of the home is the current one, whole, or the older one, whole; and
// a current one that gave its place is in the folder of the replaced files, never anywhere else. Paths are bytes here: a file's name need
// not be text. Tested by tests/unit/backup/tst_placing.cpp.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>

namespace grassfield::backup::placing {

// Something is there, a broken link included.
bool exists(const QString &path);
// Never over something that is there; errno says why not (EEXIST for that).
bool moveNew(const QString &from, const QString &to);
// Removes a folder whatever the rights of what is in it; a link or a file is left alone.
void removeTree(const QString &path);
// Removes a folder that holds nothing but folders without files. False: there is something in it, and it stays.
bool removeEmpty(const QString &path);
// Removes the files and links of `folder` that show as `relative`: a name that is not text shows with U+FFFD, as restic writes it. How many.
int drop(const QString &folder, const QString &relative);
// `path` and what it holds are on the disk, and not only in memory.
void settle(const QString &path);

// What a restore in place leaves alone, relative to the home: an item in one of `guarded`, and one that holds one of them, which may be
// entered but never replaced.
bool isKept(const QString &relative, const QStringList &guarded);
bool holdsKept(const QString &relative, const QStringList &guarded);

struct Outcome {
    int replaced = 0; // items that gave their place, now under `aside`
    QStringList left; // items that did not come back: what is there now was left alone, or could not be moved
    QString reason;   // "", "stopped", or "homefull"
};

// What came out of a backup is written by the person's account, whoever it belonged to: a program that ran as its owner must not now run as
// the person for everyone. Files in `folder` lose their set-user-ID and set-group-ID; a folder keeps the second, which only gives its group
// to what is made in it. False: one could not.
bool dropPrivileges(const QString &folder);

// Moves what `staged` holds of `chosen` (relative; empty: everything) to the same places in `home`; what else it holds stays there. A folder that is on both sides keeps its rights, and what is only in the home
// stays. An item that differs goes to the same path under `aside`, a folder made when it is needed. A folder that is a link to another
// folder now stays that link. `stopped` is asked before each item.
Outcome place(const QString &staged, const QString &home, const QString &aside, const QStringList &chosen, const QStringList &guarded,
              const std::function<bool()> &stopped);

} // namespace grassfield::backup::placing
