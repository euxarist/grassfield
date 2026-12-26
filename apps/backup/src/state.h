// backup.json (ADR-0078; ADR-0020's table): $XDG_STATE_HOME/grassfield, version 1, 0600, atomic. Written by grassfield-backup only; two of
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
    QStringList excludes; // absolute, in the home
    QList<Destination> destinations;
    qint64 warned = 0;       // when "no backup for a week" was last said
    qint64 trouble = 0;      // since when no backup worked, 0 while they do
    QString waiting;         // why the last scheduled run waited: battery, metered, absent, vault, offline; "" otherwise
    QJsonObject lastRestore; // {time, mode, folder, kept, replaced, reason}

    Destination *find(const QString &id);
    qint64 lastSuccess() const;
};

QString statePath();
// Nothing when a file is there and cannot be read or is of a later version: it is then never written over.
std::optional<State> readState();
// False when the change could not be saved.
bool updateState(const std::function<void(State &)> &change);
// $XDG_RUNTIME_DIR/grassfield, made 0700; "" without a runtime directory.
QString runtimeDir();
bool writePrivate(const QString &path, const QByteArray &bytes);

} // namespace grassfield::backup
