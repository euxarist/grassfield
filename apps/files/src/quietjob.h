#pragma once

#include <KJob>
#include <QTimer>

#include <functional>

// A job that is given up once it has said nothing for a time (stability audit ST-F04): KIO's preview job runs a thumbnailer
// out of process, one batch at a time for each size, and one that never answers (a picture that makes it spin, a file on a
// share that stopped answering) held the batch, and every thumbnail after it, for as long as the folder was shown.
namespace QuietJob
{
// Watches `job`: when the timer returned has not been started again for `ms`, `gaveUp` runs and the job is killed, quietly
// (its result is not emitted: `gaveUp` is its end). Start the timer again at each sign of life of the job (connect its own
// signals to QTimer::start()). The timer is the job's child and stops at the job's end: nothing fires once the job has ended,
// not even while its deletion waits for the event loop.
inline QTimer *watch(KJob *job, int ms, std::function<void()> gaveUp)
{
    auto *quiet = new QTimer(job);
    quiet->setSingleShot(true);
    quiet->setInterval(ms);
    QObject::connect(quiet, &QTimer::timeout, job, [job, gaveUp = std::move(gaveUp)] {
        gaveUp();
        job->kill(KJob::Quietly);
    });
    QObject::connect(job, &KJob::finished, quiet, &QTimer::stop);
    quiet->start();
    return quiet;
}
} // namespace QuietJob
