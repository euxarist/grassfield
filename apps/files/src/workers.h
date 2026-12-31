#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

class QThread;

// Files' own worker threads (audit F17): every thread Files starts for a walk (FileSearch, TagSearch), a probe of a folder's
// file system (FsKind), a check of a destination folder (FilesApp) or the removal of a staging tree (ArchiveJob) is listed
// here until it has finished. The quit waits for them, bounded (waitAll, from QCoreApplication::aboutToQuit, which the first
// tracked thread hooks: Files and the portal's panels alike), after raising stopping(): a long walk checks it at every entry
// and ends. A thread still running past the bound (a system call stuck on a dead mount) is left to the process's exit; none
// of them touches an object of the app, only data it owns.
//
// A pool with a cap (stability audit ST-F05): run() used to start a thread for every task, whatever their number (a size for
// each folder of a long listing, a look at each item of a selection), and a thread the system refuses to make never ends its
// task. At most kMaxThreads tasks of run() are young at once; the others wait their turn, in the order they came. A task that
// has run for kLongRunMs no more counts as young: a long walk, or a read stuck on a mount that stopped answering, takes no
// place from the short tasks behind it, up to kMostThreads threads in all.
namespace Workers
{
constexpr int kQuitWaitMs = 3000;
constexpr int kMaxThreads = 32;
constexpr int kLongRunMs = 10000;
constexpr int kMostThreads = 256;
// A read the person waits for (within, answer): how long the caller's thread waits for it, how long the answer may take in
// all, and how many reads may be left unanswered at once (each keeps a thread until its system call returns).
constexpr int kQuickMs = 250;
constexpr int kAnswerMs = 5000;
constexpr int kMostUnanswered = 16;

// Tracks `thread` (created, started or not) until its finished signal.
void track(QThread *thread);
// Runs `work` on a thread of its own (tracked, deleted when done), at once or when the pool has a place for it; `done` then runs
// on `context`'s thread, unless `context` was destroyed meanwhile (then nothing runs: the work's result is dropped).
void run(QObject *context, std::function<void()> work, std::function<void()> done = {});
// Raises stopping() (unless `stop` is false: a test's wait), then waits up to `ms` for every tracked thread. True when none
// is left running. The tasks that waited for a place when the app stops start then, whatever the cap.
bool waitAll(int ms, bool stop = true);
// Threads tracked and not finished yet, the tasks that wait for a place included.
int running();
// The app is quitting: a walk stops at its next entry.
bool stopping();
// Tests: a test that ran the application to its end leaves the process to the next ones, whose threads must not stop at once.
void startAgainForTests();
// Tests: the time after which a task no more counts as young (0: kLongRunMs again), and the tasks that wait for a place.
void setLongRunMsForTests(int ms);
int waiting();

// A short read of the disk that the calling thread needs now (stability audit ST-F02, ST-F03): a rename's look at its folder, the
// kind of the selected files. A local path is not a local disk, and a network folder that stopped answering used to hold the
// thread that draws the windows inside one system call, for good. `read` runs on a thread of its own, at once (never behind
// the pool's cap), and the caller waits for it `ms` at most (negative: kQuickMs): true when it ended in time. False otherwise:
// the thread is left to its system call (it holds only what `read` captured, by value), and until it returns every other read
// for `key` (the folder, by its path) is refused at once: a folder that does not answer costs the wait once, not at each look.
// With kMostUnanswered reads left behind, every read is refused until one returns (the threads do not pile up). `read` must
// capture nothing by reference and touch no object of the app.
bool within(const QString &key, int ms, std::function<void()> read);
// The same for an operation that goes on after the read (a rename, a copy): `then(true)` runs before answer() returns when the
// read ended within `quickMs` (negative: kQuickMs; the operation is as immediate as it was; 0: a read known to be long is not
// waited for). Otherwise later, on `context`'s thread: `then(true)` when the read ends, `then(false)` once kAnswerMs have
// passed without it; from then on, and until that read returns, the folder is not answering and `then(false)` runs at once.
// Exactly once, and never after `context` was destroyed. Called on `context`'s thread.
void answer(QObject *context, const QString &key, std::function<void()> read, std::function<void(bool answered)> then, int quickMs = -1);
// Whether `key` is not answering now (a read for it passed its deadline and has not returned); how many reads were left
// behind by their caller and have not returned.
bool unanswered(const QString &key);
int lateReads();
// Tests: the wait of the calling thread (0: kQuickMs again). A loaded machine may take longer to start a thread, and a test
// that counts on the immediate form sets it wide.
void setQuickMsForTests(int ms);

// within() for a value: nothing when the read did not end in time.
template <typename T, typename Read>
std::optional<T> readNow(const QString &key, Read &&reader, int ms = -1)
{
    auto result = std::make_shared<std::optional<T>>();
    if (!within(key, ms, [result, reader = std::forward<Read>(reader)]() mutable { *result = reader(); }))
        return std::nullopt;
    return std::move(*result);
}
} // namespace Workers
