// What grassfield-backup does (ADR-0104; docs/specs/backup.md): one method per verb. Every answer is a JSON object with `ok` and, when it is
// false, `reason`, a word that Settings and Files turn into a sentence.
#pragma once

#include "restic.h"
#include "state.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QSet>

#include <memory>
#include <optional>

namespace grassfield::apps {
class OngoingPublisher;
}

namespace grassfield::backup {

class Engine : public QObject
{
    Q_OBJECT
public:
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;

    // Settings
    QJsonObject state();
    QJsonObject setup(const QJsonObject &request);
    QJsonObject remove(const QString &destination);
    QJsonObject sheet(const QString &file);
    QJsonObject set(const QJsonObject &request);
    QJsonObject older();
    QJsonObject repair();
    QJsonObject now();
    QJsonObject stop();
    QJsonObject snapshots(const QString &destination);
    QJsonObject clouds();
    QJsonObject restore(const QJsonObject &request);
    // Files
    QJsonObject versions(const QString &path);
    QJsonObject list(const QString &destination, const QString &snapshot, const QString &path);
    QJsonObject fetch(const QString &destination, const QString &snapshot, const QString &path);
    QJsonObject put(const QJsonObject &request);
    // The two units
    int run(bool scheduled);
    int runRestore();

    void cancel();

private:
    enum class Ask { Never, MayAsk };
    // The destination ready to use, or the reason it is not.
    bool open(const Destination &d, Ask ask, Repository *repository, QString *reason);
    // Its repository answers with the key and is the one that was set up.
    QString verify(const Repository &repository, int limitMs);
    // Before a failure is called damage: the place is there and answers as it should. A disk that was pulled out fails like a damaged one.
    bool isStillThere(const Repository &repository);
    // `left`: the lines of what is left out, for Restic::patternsPath().
    QStringList backupArguments(const State &state, QByteArray *left) const;
    // `made`: the identifier of the backup. What could not be read is counted and named in `result`.
    QString backUp(const Repository &repository, const State &state, Destination *result, QString *made);
    // What `destination` misses of `source`, with `made` in any case.
    QString copyFrom(const Repository &source, const Repository &destination, const QString &made);
    // The identifiers of the locks there; none: they could not be listed.
    std::optional<QStringList> locksOf(const Repository &repository);
    // Removes the locks that programs left behind: only when none is of the last half hour, whoever wrote it. False: one is, or it failed.
    // `stopped`: restic just refused to work because of one. When it did not, a damaged lock on a server is one that it passes (an empty file,
    // left by an upload that ended too soon), and stays: the only way to remove it there removes all the others too.
    bool clearOldLocks(const Repository &repository, bool *removed, bool stopped);
    // These locks, whose age nothing says, were already there half an hour ago: a program at work has written another in place of its own since.
    // The first time, it is written down that they are there.
    bool wereThereBefore(const QString &destination, const QStringList &locks);
    // Nothing else is at work there, so that things may be removed. Never when a lock was taken away less than ten minutes ago, now included:
    // only a clock says that a lock is old, and it may be wrong. A program at work has then written its lock again.
    bool isAlone(const Repository &repository);
    // Whether the lock that was taken away there, if one was, is that long ago.
    bool lockIsLongGone(const QString &destination);
    bool makeRoom(const Repository &repository, const QString &keep);
    // What the backup that did not fit adds to a place where only the newest of this account's stays, -1 when it is not known; `from`, `made`:
    // as copyFrom's, or none.
    qint64 needs(const Repository &repository, const State &state, const Repository *from, const QString &made);
    // The size of these backups together, as they are kept (none: of all of them). -1 when it is not known.
    qint64 sizeOf(const Repository &repository, const QStringList &snapshots);
    enum class Goes { AllButNewest, WhatNoBackupHolds };
    // How much could be written there once these went, as restic counts it. -1 when that is not known.
    qint64 roomWithout(const Repository &repository, Goes what);
    // `gave`: set when backups went, whether or not that made room.
    bool dropOldest(const Repository &repository, bool *gave);
    bool prune(const Repository &repository);
    void tidy(const Repository &repository, const QString &keep, Destination *result, qint64 now);
    QList<Snapshot> snapshotsOf(const Repository &repository, QString *reason);
    // What a restore did.
    struct Restored {
        QString reason;
        QString folder;     // the new folder, or that of the replaced files
        int replaced = 0;
        QStringList missed; // what did not come back
    };
    Restored restoreInNewFolder(const Repository &repository, const Snapshot &snapshot, const QStringList &items);
    Restored restoreInPlace(const Repository &repository, const Snapshot &snapshot, const QStringList &items);
    // Into an empty hidden folder. An item that cannot be read whole is not left there: it is in `missed`.
    QString restoreInto(const Repository &repository, const Snapshot &snapshot, const QString &target, const QByteArray &patterns, QStringList *missed);
    // Which of these items are in `folder` now with the same contents as in the backup.
    QSet<QString> unchangedIn(const QString &folder, const Repository &repository, const Snapshot &snapshot, const QStringList &items, QString *reason);
    void recordRestore(const QString &mode, const Restored &restored);
    // A hidden folder in `folder`, known to backup.json until it is dropped; "" when it cannot be made.
    QString makeStaging(const QString &folder);
    void dropStaging(const QString &staging);
    // What a program that was ended left behind, and what was looked at yesterday.
    void cleanUp(const State &state);
    void cleanPreviews();
    // What a restore never replaces, relative to the home: the Vault, the settings of the backups, and the backups themselves.
    QStringList guarded(const State &state) const;
    // One item of a backup into a new folder beside `target`'s place; "" when it failed.
    QString stage(const Repository &repository, const QString &snapshot, const QString &path, const QString &folder, QString *reason);
    // `done`, `total`: bytes, 0 when they are not known.
    void progress(const QString &phase, const QString &name, double fraction, double done = 0, double total = 0);
    void progressLine(const QByteArray &line, const QString &phase, const QString &name);
    void endProgress(bool finished);
    void warnWhenLate();
    // Said once: when a place that was good is found damaged.
    void warnOfDamage(const Destination &d);
    // Said once: backup.json cannot be read, and no backup is made.
    void warnOfState();
    void notify(const QString &title, const QString &body);
    // `owner`: State::owner, whose backups the sheet's commands bring back.
    QString sheetText(const QList<QPair<Destination, QString>> &keys, const QString &owner) const;

    QString m_home;
    QString m_host;
    QString m_owner; // State::owner
    Restic m_restic;
    std::unique_ptr<apps::OngoingPublisher> m_ongoing;
    QElapsedTimer m_began, m_lastWrite;
    QString m_operation;
    bool m_overtime = false; // the run reached its time limit (engine.cpp kRunLimitMs) and stopped restic itself
};

} // namespace grassfield::backup
