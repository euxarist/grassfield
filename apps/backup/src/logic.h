// The rules of grassfield-backup that need no disk, no bus and no restic (ADR-0104; docs/specs/backup.md): the key's form, the
// destinations as they are kept in backup.json and as restic names them, what restic's output means, which versions of a file
// differ, and the names of what a restore writes. Tested by tests/unit/backup/tst_logic.cpp.
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <utility>

namespace grassfield::backup {

// The tag of every backup Grassfield makes: another program's backups in the same repository are never listed or removed.
inline constexpr char kTag[] = "grassfield";
// Its second tag says whose it is: this, then the identifier of one account of one computer (State::owner). Two computers may have the
// same name, and one place may serve both.
inline constexpr char kOwnerTag[] = "grassfield-";
bool isOwner(const QString &identifier); // 16 hexadecimal digits
// What backup.json keeps of the computer that wrote it: from /etc/machine-id, made ours, since that identifier is not to be given away
// (machine-id(5)). "" when there is none.
QString machineMark(const QByteArray &machineId);
// The folder made in the place the person picks.
inline constexpr char kFolderName[] = "Grassfield Backups";
// Unfinished restores: hidden, and left out of the backups.
inline constexpr char kStagingPrefix[] = ".grassfield-restore-";

// --- the key (ADR-0104 section 4) ---------------------------------------------------------------------------------------------

inline constexpr int kKeyLength = 30; // characters of the 32-character alphabet: 150 bits
// `random`: at least kKeyLength bytes from the system's random source. "" when there are fewer.
QString makeKey(const QByteArray &random);
// What a person typed or pasted, as makeKey writes it: case, spaces and dashes do not matter, O reads as 0, I and L as 1. ""
// when it is not a key of this form.
QString normalizeKey(const QString &typed);
// One that makeKey made, here or on another computer; not the password of another program's backups.
bool isOwnKey(const QString &key);
// The keys in the text of a recovery sheet, in its order: those of makeKey's form, and in a sheet as grassfield-backup writes it the passwords
// of another program's backups too. None when it is not one.
QStringList keysInSheet(const QString &text);
// Its lines that say where the backups are: "  • Name — address".
inline const QString kSheetPlace = QStringLiteral("  • "), kSheetWhere = QStringLiteral(" — ");
QStringList placesInSheet(const QString &text);

// --- destinations -------------------------------------------------------------------------------------------------------------

struct Destination {
    QString id;   // 8 hexadecimal digits, made at set-up
    QString kind; // folder, disk, s3, sftp, smb, webdav, rclone
    QString name; // what the person sees
    // folder and disk
    QString path;   // the repository's folder when it was set up
    QString device; // its file system: "uuid:<uuid>", or "source:<source>" for one without (a mounted share)
    QString inside; // the repository's folder from its file system's mount point
    // s3; webdav: the address in endpoint
    QString endpoint, bucket, region;
    // sftp and smb; webdav: the user
    QString host, user;
    int port = 0;
    // smb
    QString share, domain;
    // rclone: the name of a cloud in the person's own settings of rclone
    QString remote;
    QString folder; // all but folder and disk: the folder there

    QString repository; // restic's own identifier, recorded at set-up
    bool sheet = false; // its key is on a recovery sheet that was saved
    // That sheet is older than this place in the list, or than this computer's identifier: it opens the backups, but does not say where they
    // are, or how to get this computer's own.
    bool sheetOlder = false;
    // What happened (ms since the epoch, 0 for never)
    qint64 lastSuccess = 0, lastAttempt = 0, lastPrune = 0, lastCheck = 0;
    QString lastResult; // "ok", or why not (Reason below)
    qint64 bytes = 0;   // the size of the repository
    int backups = 0;
    int others = 0;  // the backups there that this account of this computer did not make: they are never removed from here
    int unread = 0;  // files of the last backup that could not be read
    QStringList unreadNames; // the first of them (shownName())
    int damaged = 0; // 1 when the last verification found a problem, or when a copy could not be read from it
    qint64 trouble = 0; // since when no backup reaches it, 0 while they do
    qint64 warned = 0;  // when that was said
    // When a lock was taken away there (uptime()), 0 when that is long ago; `barred`: it was the lock of a program that removes things.
    qint64 unlocked = 0;
    bool barred = false;
    // The locks whose age nothing says (damaged, or dated in the future), and when they were first seen (uptime()).
    QStringList undated;
    qint64 undatedSince = 0;
    // Everything is kept, old backups went to make room, and the new one still did not fit: no other goes there before one does, or before
    // the person changes what is saved or kept.
    bool gaveUp = false;

    bool local() const { return kind == QLatin1String("folder") || kind == QLatin1String("disk"); }
    // Reached through rclone (ADR-0104 section 8).
    bool throughRclone() const { return kind == QLatin1String("smb") || kind == QLatin1String("webdav") || kind == QLatin1String("rclone"); }
    // For restic -r; `where` is the folder a local one was found in now.
    QString location(const QString &where = QString()) const;
    // For people: the folder, or the server and the folder on it.
    QString address() const;
};

QJsonObject toJson(const Destination &d);
// A destination of backup.json; its id is empty when the entry is not one (it is then dropped).
Destination destinationFrom(const QJsonObject &o);

// A path as backup.json keeps it, to be read by a person: its middle goes when it is very long, and what would only be escaped. Another
// program chooses the names (an archive), and the file has a size that it must not pass (kMostState).
QString shownName(const QString &path);

// The fields of a server the person typed, checked and completed. An empty string, or the reason: "address", "bucket", "user",
// "folder", "port", "share", "cloud".
QString checkServer(Destination &d);
// A server reached without encryption: whoever is on the way sees what comes and goes, and could change it.
bool isPlain(const Destination &d);

// --- rclone (ADR-0104 section 8) ----------------------------------------------------------------------------------------------

// The remote that a share or a WebDAV server is for rclone: made of the environment of that one child, in no file.
inline constexpr char kRemote[] = "grassfield";
// A WebDAV address without encryption: the account's password would travel in the clear.
bool isPlain(const Destination &d);
// What rclone's environment says of a share or a WebDAV server; `obscured`: its password as rclone wants it.
QList<QPair<QString, QString>> remoteSettings(const Destination &d, const QString &obscured);
struct Cloud {
    QString name, type;
};
// rclone listremotes --json: only the names that restic can be given.
QList<Cloud> parseClouds(const QByteArray &json);

// --- restic -------------------------------------------------------------------------------------------------------------------

bool isSnapshotId(const QString &id);
// restic's dates (RFC 3339 with nanoseconds) since the epoch, 0 when it is none.
qint64 nanoseconds(const QString &iso);
// `path` as a pattern that matches itself only (restic's patterns are Go's filepath.Match).
QString escapePattern(const QString &path);
// The same as one line of a pattern file, where restic also trims spaces, reads variables and ends a line at a newline. A character that
// cannot be written there, or that restic could not say (a name that is not UTF-8), is `?`: any one character.
QByteArray patternLine(const QString &pattern);
// The lines for these items (relative, in the order of restic's list). Past `most`, folders stand for what they hold: the restore brings
// more than was asked for, and only placing::place() knows what was.
QByteArray patternFile(const QStringList &items, qsizetype most = 5000);
// What is kept: "year" (retention()) or "all", until the space runs out.
inline constexpr char kKeepYear[] = "year";
inline constexpr char kKeepAll[] = "all";
QStringList retention();
// Why restic failed: "missing" (no repository there), "key", "busy", "full", "offline", "login", "hostkey", "readonly",
// "stopped", "certificate", "share" (no such shared folder), "cloud" (rclone has no such cloud), "locked" (rclone's settings ask for a
// password), or "failed".
QString reasonFor(int exitCode, const QString &errors);
// Whether trying again is of no use: the server was reached and refused. One that cannot be reached may come back.
bool isRefusal(const QString &reason);
QStringList excludesFor(const QString &home, const QStringList &destinationFolders, const QStringList &chosen);

struct Snapshot {
    QString id, host, root;
    QString original; // of a copy: the backup it was copied from
    QString owner;    // State::owner of who made it, "" when its tags do not say
    qint64 time = 0;
    qint64 files = 0, bytes = 0;
    qint64 added = 0; // what it added to the repository
};
// How many of them `owner` did not make.
int madeByOthers(const QList<Snapshot> &snapshots, const QString &owner);
// restic forget --dry-run --json: the dates of the backups that would go, as restic writes them (a copy keeps the date of its backup).
QStringList forgottenDates(const QByteArray &json);
// restic snapshots --json, oldest first, whoever made them. `root`: the folder saved, or the one that holds them all.
QList<Snapshot> parseSnapshots(const QByteArray &json);
// Everything is kept and the space ran out: the oldest quarter of the backups of `owner`, at least one, never its newest.
QStringList oldest(const QList<Snapshot> &snapshots, const QString &owner);
// restic forget --prune --dry-run --json: the bytes that would go, -1 when it does not say.
qint64 prunedBytes(const QByteArray &out);
// What a backup of the home adds to a place where only the newest of the older ones stays. restic's own trial says less: what any of them holds
// is there for it, and a file that only the ones that go hold (deleted a month ago, back today) has to be sent again. So what it finds there
// already must be in the newest one: a file of the same size and the same date (moving one changes neither), or the same file, changed in a
// part. Else it is counted.
class Addition
{
public:
    struct File {
        qint64 size = 0; // 0: not a file
        qint64 held = 0; // of them, what it takes on the disk: the holes of a virtual machine's disk are nothing for restic either
        qint64 time = 0; // of its last change, in nanoseconds
    };
    // One line of restic backup --dry-run --json -vv. `find`: a file of the home, as it is now.
    void tried(const QByteArray &line, const std::function<File(const QString &)> &find);
    // One line of restic ls --json of the newest backup, after the trial. Not needed when nothing isInDoubt().
    void listed(const QByteArray &line);
    bool isInDoubt() const { return m_added >= 0 && !m_files.isEmpty(); }
    qint64 bytes() const; // -1: the trial did not end

private:
    using Key = std::pair<qint64, qint64>; // size and date
    struct Same {
        qint64 held = 0;
        qint64 sent = 0; // what no backup holds
        bool there = false;
    };
    qint64 m_added = -1;
    QHash<Key, Same> m_files;
    QHash<QString, Key> m_changed; // the files that a backup holds a part of
};
// Whether a backup that adds `needed` can go in `room`, with its lists and what the file system takes for itself. -1, not known: it cannot.
bool fits(qint64 needed, qint64 room);
// What `source` has and `destination` misses, of `owner`: `made`, the backup just made, and every one newer than the destination's
// newest. A date in the future (a clock that was wrong) says nothing of what is new.
QStringList toCopy(const QList<Snapshot> &source, const QList<Snapshot> &destination, const QString &owner, const QString &made, qint64 now);
// `id`, or a copy of it, is there. `source`: where it was made.
bool hasBackup(const QList<Snapshot> &destination, const QList<Snapshot> &source, const QString &id);
// restic cat lock: when it was written, 0 when that cannot be read.
qint64 lockTime(const QByteArray &json);
// restic cat lock: of a program that removes things, or one that cannot be read.
bool isExclusiveLock(const QByteArray &json);
// restic cat lock, when it failed: the lock was read and is damaged or empty. Not what a place says that does not answer, or refuses.
bool isDamagedLock(const QByteArray &errors);
// The latest of the times a lock gives, 0 when none can be true: one more than an hour ahead was written by a clock that was wrong.
qint64 lockAge(const QList<qint64> &times, qint64 now);
// Whether a program at work has had the time to write its lock again since `then` (it does so every five minutes, under another name; twice
// that). Both are the time since the computer started, which nobody sets; after a restart only the time since then is sure.
bool lockHadTime(qint64 then, qint64 uptime, qint64 wait = 10 * 60 * 1000);

// The version of one item found in one backup.
struct Found {
    QString destination, snapshot;
    qint64 taken = 0; // the backup's time
    QString type;     // file, dir, symlink
    qint64 size = 0;
    QString mtime; // restic's own text: nanoseconds matter to tell two versions apart
    QString path;  // in the backup
    QString owner, host; // whose backup it is
};
// restic find --json for one item (`path`: exactly that one), with the times of the snapshots.
QList<Found> parseFind(const QByteArray &json, const QString &path, const QString &destination, const QList<Snapshot> &snapshots);
// Newest first: one entry per different version, each with every place that has it. A folder has one per backup: what is in it
// may have changed without its own date. `from`: the other computer it comes from, when no backup of `owner` has it.
QJsonArray mergeVersions(const QList<Found> &found, const QString &owner);

// --- names --------------------------------------------------------------------------------------------------------------------

// "Report (2026-12-24 14.05).pdf": the name of a version put back beside the current one; `n` from 2 on is added when the name is
// taken.
QString besideName(const QString &name, const QDateTime &when, bool folder, int n = 1);
// `relative` with no "..", no empty part, and not absolute; "" stays "" (the whole home). `ok` false otherwise.
QString cleanRelative(const QString &relative, bool *ok);
// An absolute path with no empty part, no "." and no "..".
bool isPlainPath(const QString &path);
// True when `path` is `root` or in it.
bool isWithin(const QString &path, const QString &root);
// The folders of `home` where another disk opens, which restic's --one-file-system leaves out: from /proc/self/mountinfo, so that no disk or
// server is asked. `isAnother`: for one of the home's own file system, whether it is another part of it all the same (a btrfs subvolume),
// and not a second way to a folder of it. The outermost ones only.
QStringList mountsIn(const QByteArray &mountinfo, const QString &home, const std::function<bool(const QString &)> &isAnother);

} // namespace grassfield::backup
