// One restic command at a time (ADR-0104 section 2). The keys go through pipes (/dev/fd/3 and /dev/fd/4), never in an argument or the
// environment; only an S3 server's identifiers, and the account of a share or a WebDAV server for the rclone that restic starts, are in the
// environment, where these programs want them. The names of files and folders to take or to leave out go through /dev/fd/5. restic gets a small environment of its own: no RESTIC_*, AWS_* or RCLONE_* variable of
// the session reaches it.
#pragma once

#include "logic.h"
#include "vault.h"

#include <QByteArray>
#include <QObject>
#include <QStringList>

#include <functional>

class QProcess;
class QTimer;

namespace grassfield::backup {

struct Repository {
    Destination destination;
    QString where; // the folder of a local one
    vault::Secret secret;
};

class Restic : public QObject
{
    Q_OBJECT
public:
    struct Result {
        int code = -1;
        QByteArray out; // empty when the lines were handed out
        QString reason; // "" when it worked (reasonFor)
        QByteArray said; // its last words on stderr when it failed
        int errors = 0; // the errors restic reported on single files
        QStringList items; // these files, as restic names them (the first ones: kMostItems)
        bool ok() const { return reason.isEmpty(); }
    };
    using Line = std::function<void(const QByteArray &)>;
    static constexpr int kMostItems = 10000;
    // For --include-file and --exclude-file.
    static QString patternsPath() { return QStringLiteral("/dev/fd/5"); }

    // Runs `arguments` on `repository`; `from`: the repository a copy comes from; `patterns`: what patternsPath() holds. `limitMs` 0: as
    // long as it takes. A cancelled Restic runs nothing more.
    Result run(const Repository &repository, const QStringList &arguments, int limitMs = 0, const Line &line = {}, const Repository *from = nullptr,
               const QByteArray &patterns = {});

    void cancel();
    bool cancelled() const { return m_cancelled; }
    static QString program();

    // rclone, for the places that go through it (ADR-0104 section 8): an optional package.
    static QString rclone();
    static bool hasRclone();
    // The clouds of the person's own settings of rclone; `reason` "rclone" (not installed) or "locked".
    QList<Cloud> clouds(QString *reason);

private:
    // `password` in the form rclone wants (no protection: its own spelling). It goes in and comes out through pipes.
    QString obscured(const QString &password);

    QPair<QString, QString> m_obscured; // the last one asked for
    QProcess *m_process = nullptr;
    QTimer *m_end = nullptr; // of m_process: kills it when it does not stop by itself
    bool m_cancelled = false;
};

} // namespace grassfield::backup
