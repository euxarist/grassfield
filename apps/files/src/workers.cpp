#include "workers.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QTimer>
#include <QVariant>
#include <QWaitCondition>

#include <atomic>
#include <utility>

namespace
{
QMutex g_mutex;
QList<QThread *> g_threads; // under g_mutex: every tracked thread, the ones that wait for a place included
QHash<QThread *, qint64> g_started; // under g_mutex: the tasks of run() that run, and when each started (g_clock)
QList<QThread *> g_waiting; // under g_mutex: the tasks of run() that wait for a place, the oldest first
QElapsedTimer g_clock; // under g_mutex
std::atomic_bool g_stopping{false};
std::atomic_int g_longRunMs{Workers::kLongRunMs};
std::atomic_bool g_lookArmed{false};
std::atomic_int g_quickMs{Workers::kQuickMs};

// One read the caller waits for (within, answer).
struct Read {
    QMutex mutex;
    QWaitCondition ended;
    bool done = false; // under mutex
    bool late = false; // under g_mutex: its caller stopped waiting before it ended
    bool told = false; // answer(): `then` has run; only ever touched on the context's thread
};
int g_late = 0; // under g_mutex: the reads whose caller stopped waiting and that have not ended (each keeps a thread)
QHash<QString, std::shared_ptr<Read>> g_unanswered; // under g_mutex: by key, the reads past their deadline that have not ended

// Once per application object (a test may make several in turn): the bounded join at quit.
void hookQuit()
{
    QCoreApplication *app = QCoreApplication::instance();
    if (!app || app->property("_gf_workers_hooked").toBool())
        return;
    app->setProperty("_gf_workers_hooked", true);
    QObject::connect(app, &QCoreApplication::aboutToQuit, app, [] {
        Workers::waitAll(Workers::kQuitWaitMs);
        g_lookArmed.store(false); // its timer goes with the application: the next one arms its own
    });
}

// Under g_mutex: starts the tasks that wait while the pool has a place. A thread is started under the lock, so that a task
// is either waiting or running for whoever looks (waitAll).
void startWaiting()
{
    if (g_stopping.load())
        return;
    if (!g_clock.isValid())
        g_clock.start();
    while (!g_waiting.isEmpty() && g_started.size() < Workers::kMostThreads) {
        const qint64 now = g_clock.elapsed();
        const qint64 longRun = g_longRunMs.load();
        int young = 0;
        for (auto it = g_started.cbegin(); it != g_started.cend(); ++it) {
            if (now - it.value() < longRun)
                ++young;
        }
        if (young >= Workers::kMaxThreads)
            return;
        QThread *thread = g_waiting.takeFirst();
        g_started.insert(thread, now);
        thread->start();
    }
}

// Tasks wait and no thread may end soon (each one a long walk, or stuck): looked at again when the oldest stop counting as
// young. On the application's thread; without an application nothing looks (a finished thread still does).
void lookLater()
{
    QCoreApplication *app = QCoreApplication::instance();
    if (!app || g_lookArmed.exchange(true))
        return;
    QMetaObject::invokeMethod(
        app,
        [app] {
            hookQuit();
            QTimer::singleShot(qMax(1, g_longRunMs.load() / 2), app, [] {
                g_lookArmed.store(false);
                bool more = false;
                {
                    QMutexLocker lock(&g_mutex);
                    startWaiting();
                    more = !g_waiting.isEmpty() && !g_stopping.load();
                }
                if (more)
                    lookLater();
            });
        },
        Qt::QueuedConnection);
}

// Starts `read` on a tracked thread of its own, outside the pool's cap.
void startRead(const QString &key, const std::shared_ptr<Read> &state, std::function<void()> read, QObject *context = nullptr,
               std::function<void()> ended = {})
{
    QThread *thread = QThread::create([key, state, read = std::move(read)] {
        read();
        {
            QMutexLocker lock(&state->mutex);
            state->done = true;
            state->ended.wakeAll();
        }
        // Answered after all: the folder is read again. Only this read's own mark (the key may be another read's by now).
        QMutexLocker lock(&g_mutex);
        if (state->late)
            --g_late;
        const auto it = g_unanswered.constFind(key);
        if (it != g_unanswered.cend() && it.value() == state)
            g_unanswered.erase(it);
    });
    if (context && ended)
        QObject::connect(thread, &QThread::finished, context, [ended = std::move(ended)] { ended(); }, Qt::QueuedConnection);
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    Workers::track(thread);
    thread->start();
}

// Waits for the read up to `ms`. False when it had not ended: it is then counted as late and, with `unanswered`, its folder is
// listed as not answering, in the same breath (the read's own end takes both away only after `done`, so neither outlives it).
bool waitFor(const QString &key, const std::shared_ptr<Read> &state, int ms, bool unanswered)
{
    QMutexLocker lock(&state->mutex);
    const QDeadlineTimer deadline(ms);
    while (!state->done) {
        if (!state->ended.wait(&state->mutex, deadline))
            break;
    }
    if (state->done)
        return true;
    QMutexLocker all(&g_mutex);
    if (!std::exchange(state->late, true))
        ++g_late;
    if (unanswered)
        g_unanswered.insert(key, state);
    return false;
}

// Whether a read for `key` may start now.
bool mayRead(const QString &key)
{
    QMutexLocker lock(&g_mutex);
    return !g_unanswered.contains(key) && g_late < Workers::kMostUnanswered;
}
} // namespace

namespace Workers
{
void track(QThread *thread)
{
    if (!thread)
        return;
    {
        QMutexLocker lock(&g_mutex);
        g_threads.append(thread);
    }
    // Emitted by the thread itself as it ends: forgotten there and then (the object is deleted later, on its own thread), and
    // its place given to the task that waits for one.
    QObject::connect(
        thread, &QThread::finished, thread,
        [thread] {
            QMutexLocker lock(&g_mutex);
            g_threads.removeAll(thread);
            if (g_started.remove(thread))
                startWaiting();
        },
        Qt::DirectConnection);
    if (QThread::currentThread() == (QCoreApplication::instance() ? QCoreApplication::instance()->thread() : nullptr))
        hookQuit();
}

void run(QObject *context, std::function<void()> work, std::function<void()> done)
{
    QThread *thread = QThread::create(std::move(work));
    if (context && done)
        QObject::connect(thread, &QThread::finished, context, [done = std::move(done)] { done(); }, Qt::QueuedConnection);
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    track(thread);
    bool waits = false;
    {
        QMutexLocker lock(&g_mutex);
        if (g_stopping.load()) {
            // The app is quitting: what it starts now (the removal of a staging tree) runs at once, as it always did.
            if (!g_clock.isValid())
                g_clock.start();
            g_started.insert(thread, g_clock.elapsed());
            thread->start();
        } else {
            g_waiting.append(thread);
            startWaiting();
            waits = g_waiting.contains(thread);
        }
    }
    if (waits)
        lookLater();
}

bool waitAll(int ms, bool stop)
{
    if (stop) {
        // What waits for a place starts now, cap or not, as every task did before the cap: each looks at stopping() and ends, and
        // a removal that was owed is done. Past kMostThreads a task never runs: its thread object goes, on the thread that made it.
        QList<QThread *> never;
        {
            QMutexLocker lock(&g_mutex);
            g_stopping.store(true);
            if (!g_clock.isValid())
                g_clock.start();
            while (!g_waiting.isEmpty() && g_started.size() < kMostThreads) {
                QThread *thread = g_waiting.takeFirst();
                g_started.insert(thread, g_clock.elapsed());
                thread->start();
            }
            never = g_waiting;
            g_waiting.clear();
            for (QThread *thread : std::as_const(never))
                g_threads.removeAll(thread);
        }
        for (QThread *thread : std::as_const(never))
            thread->deleteLater();
    }
    // No event is processed while this waits: a thread listed above is not deleted under it (deleteLater needs the loop).
    const QDeadlineTimer deadline(ms);
    for (;;) {
        QList<QThread *> threads;
        bool waits = false;
        {
            QMutexLocker lock(&g_mutex);
            threads = g_threads;
            waits = !g_waiting.isEmpty();
            for (QThread *thread : std::as_const(g_waiting))
                threads.removeAll(thread);
        }
        for (QThread *thread : std::as_const(threads)) {
            if (!thread->wait(deadline))
                return false;
        }
        // A test's wait: the tasks that waited for a place have started as the others ended, and are waited for in turn.
        if (!waits)
            return true;
        if (deadline.hasExpired())
            return false;
        if (threads.isEmpty())
            QThread::msleep(1); // nothing ran: the place comes with time (startWaiting, lookLater)
        QMutexLocker lock(&g_mutex);
        startWaiting();
    }
}

int running()
{
    QMutexLocker lock(&g_mutex);
    return int(g_threads.size());
}

bool stopping()
{
    return g_stopping.load();
}

void startAgainForTests()
{
    g_stopping.store(false);
}

void setLongRunMsForTests(int ms)
{
    g_longRunMs.store(ms > 0 ? ms : kLongRunMs);
}

int waiting()
{
    QMutexLocker lock(&g_mutex);
    return int(g_waiting.size());
}

bool within(const QString &key, int ms, std::function<void()> read)
{
    if (!mayRead(key))
        return false;
    auto state = std::make_shared<Read>();
    startRead(key, state, std::move(read));
    return waitFor(key, state, ms < 0 ? g_quickMs.load() : ms, true);
}

void answer(QObject *context, const QString &key, std::function<void()> read, std::function<void(bool answered)> then, int quickMs)
{
    if (!mayRead(key)) {
        then(false);
        return;
    }
    auto state = std::make_shared<Read>();
    // `told` is the context's thread's alone: the wait below, the read's end and the deadline all run there.
    const auto tell = [state, then = std::move(then)](bool answered) {
        if (std::exchange(state->told, true))
            return;
        then(answered);
    };
    startRead(key, state, std::move(read), context, [tell] { tell(true); });
    if (waitFor(key, state, quickMs < 0 ? g_quickMs.load() : quickMs, false)) {
        tell(true);
        return;
    }
    // Slow is not unanswered: until the deadline another operation on the same folder asks for itself. Past it, the folder is
    // not asked again until this read returns.
    QTimer::singleShot(kAnswerMs, context, [key, state, tell] {
        if (!state->told)
            tell(waitFor(key, state, 0, true));
    });
}

bool unanswered(const QString &key)
{
    QMutexLocker lock(&g_mutex);
    return g_unanswered.contains(key);
}

int lateReads()
{
    QMutexLocker lock(&g_mutex);
    return g_late;
}

void setQuickMsForTests(int ms)
{
    g_quickMs.store(ms > 0 ? ms : kQuickMs);
}
} // namespace Workers
