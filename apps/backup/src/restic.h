// One restic command at a time (ADR-0104 section 2). The keys go through pipes (/dev/fd/3 and /dev/fd/4), never in an argument or the
// environment; only an S3 server's identifiers are in the environment, where restic wants them. restic gets a small environment
// of its own: no RESTIC_* or AWS_* variable of the session reaches it.
#pragma once

#include "logic.h"
#include "vault.h"

#include <QByteArray>
#include <QObject>
#include <QStringList>

#include <functional>

class QProcess;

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
        int errors = 0; // the errors restic reported on single files
        bool ok() const { return reason.isEmpty(); }
    };
    using Line = std::function<void(const QByteArray &)>;

    // Runs `arguments` on `repository`; `from`: the repository a copy comes from. `limitMs` 0: as long as it takes. A cancelled Restic
    // runs nothing more.
    Result run(const Repository &repository, const QStringList &arguments, int limitMs = 0, const Line &line = {}, const Repository *from = nullptr);

    void cancel();
    bool cancelled() const { return m_cancelled; }
    static QString program();

private:
    QProcess *m_process = nullptr;
    bool m_cancelled = false;
};

} // namespace grassfield::backup
