#include "synconce.h"

#include "devices.h"

#include <QCoreApplication>
#include <QMetaEnum>

#include <cstdio>

namespace passwords {

int syncOnce(Vault *vault, const QString &folder, const QDBusConnection &system, int waitMs, int limitMs)
{
    Sync sync(vault, folder);
    if (!sync.on())
        return 0;
    // More than the slowest file that the bounds allow; a folder on a server that does not answer is left, and the window says so.
    QTimer::singleShot(limitMs, &sync, [&sync] {
        sync.giveUp();
        std::fputs("grassfield-passwords: the synchronisation took too long\n", stderr);
        QCoreApplication::exit(0);
    });
    QObject::connect(&sync, &Sync::finished, qApp, [](const Sync::Report &report) {
        // (the kind of trouble and numbers: no name of a file, of a site or of a person)
        if (report.problem != Sync::Problem::None && report.problem != Sync::Problem::VaultLocked)
            std::fprintf(stderr, "grassfield-passwords: synchronisation: %s\n", QMetaEnum::fromType<Sync::Problem>().valueToKey(int(report.problem)));
        QCoreApplication::exit(0);
    });
    // A browser writes several items at a time: they go together.
    QTimer::singleShot(waitMs, qApp, [&sync, system] {
        sessionOpen(system, &sync, [&sync](bool open) {
            if (open)
                sync.run();
            else
                QCoreApplication::exit(0);
        });
    });
    // (run() says nothing when it was turned off meanwhile)
    QObject::connect(&sync, &Sync::changed, qApp, [&sync] {
        if (!sync.on())
            QCoreApplication::exit(0);
    });
    return QCoreApplication::exec();
}

} // namespace passwords
