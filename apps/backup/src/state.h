// backup.json (ADR-0104; ADR-0020's table): $XDG_STATE_HOME/grassfield, version 1, 0600, atomic. Written by grassfield-backup only; two of
// them at once (Settings while a backup runs) take turns: every change reads the file again under a lock.
#pragma once

#include "logic.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace grassfield::backup {

struct State {
    bool automatic = true;
    qint64 pausedUntil = 0;
    QString keep = QLatin1String(kKeepYear); // or kKeepAll
    QStringList excludes; // absolute, in the home
    QList<Destination> destinations;
    // This account of this computer in the tags of its backups (kOwnerTag), made at the first set-up. Read as "", so made again, in a home that
    // was copied to another computer: two that share one would remove each other's backups.
    QString owner;
    QString machine; // the computer that wrote this (machineMark())
    QString waiting;         // why the last scheduled run waited: battery, metered, absent, vault, offline, nosheet; "" otherwise
    // {time, mode, folder, replaced, missed, missedNames, reason}. "interrupted" is written before the first file moves: it is what stays
    // when nothing could be written after that; `told` when that was said.
    QJsonObject lastRestore;
    static constexpr int kMostSheets = 20;
    QStringList sheetsAt; // the files of the recovery sheets that were saved or used on the disk of the home, the last one first, while they are there
    bool sheetAway = false; // it was saved elsewhere since
    QStringList sheetsSpare; // the SHA-256 of those of `sheetsAt` that open and say nothing that the one saved elsewhere does not: only these can be deleted without loss
    QStringList unfinished;  // hidden folders where files of a backup are being written (kStagingPrefix)

    Destination *find(const QString &id);
    qint64 lastSuccess() const;
};

QString statePath();
// Nothing when a file is there and cannot be read or is of a later version: it is then never written over.
std::optional<State> readState();
// False when the change could not be saved.
bool updateState(const std::function<void(State &)> &change);
// Puts a file that readState() cannot read aside, beside it and with the date in its name, so that another one can be made. False when it
// can be read, or could not be moved.
bool setStateAside();
// $XDG_RUNTIME_DIR/grassfield, made 0700; "" without a runtime directory.
QString runtimeDir();
// Whole or not at all, for the person only. `anywhere`: also where the file system knows no permissions.
bool writePrivate(const QString &path, const QByteArray &bytes, bool anywhere = false);

} // namespace grassfield::backup
