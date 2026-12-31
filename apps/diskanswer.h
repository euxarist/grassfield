// Whether a disk answers, without holding the caller for long. Shared by the Terminal (the folder a pane opens in) and the Viewer
// (the file its window is about to read).
//
// A path on a server that no longer answers keeps a plain stat() for minutes, and the caller is the interface's thread (stability
// audit of 2026-12-30, ST-A04 and ST-A09). The disk is asked on a thread of its own, and waited for until `ms` after the question was
// first put: a second question under the same key while the first is still out costs nothing more. The question ends by itself,
// whenever the server gives up.
#pragma once

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QString>

#include <chrono>
#include <condition_variable>
#include <fcntl.h>
#include <functional>
#include <memory>
#include <mutex>
#include <system_error>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace grassfield::apps {

enum class DiskAnswer {
    None, // no answer in time
    No,
    Yes
};

// An answer that came after everyone stopped waiting says how the disk was then: past this it is asked again.
constexpr int kDiskAnswerKeptMs = 2000;

// `ask`'s answer about what `key` names, or None after `ms`.
inline DiskAnswer askDisk(const QString &key, int ms, const std::function<bool()> &ask)
{
    using Clock = std::chrono::steady_clock;
    struct Question {
        Clock::time_point put;
        bool done = false, yes = false;
    };
    struct Questions {
        std::mutex lock;
        std::condition_variable answered;
        QHash<QString, Question> open;
    };
    // Kept by the threads too: a question still out when the process ends writes into it.
    static const std::shared_ptr<Questions> all = std::make_shared<Questions>();
    std::unique_lock<std::mutex> held(all->lock);
    auto question = all->open.find(key);
    if (question != all->open.end() && question->done && Clock::now() - question->put > std::chrono::milliseconds(kDiskAnswerKeptMs)) {
        all->open.erase(question);
        question = all->open.end();
    }
    if (question == all->open.end()) {
        const Clock::time_point put = Clock::now();
        question = all->open.insert(key, Question{put});
        try {
            std::thread([questions = all, key, ask, put] {
                const bool yes = ask();
                {
                    const std::lock_guard<std::mutex> lock(questions->lock);
                    questions->open.insert(key, Question{put, true, yes});
                }
                questions->answered.notify_all();
            }).detach();
        } catch (const std::system_error &) {
            // No thread to ask with: not asked on this one, and not left as a question that is out.
            all->open.remove(key);
            return DiskAnswer::None;
        }
    }
    const Clock::time_point until = question->put + std::chrono::milliseconds(ms);
    all->answered.wait_until(held, until, [&] { return all->open.value(key).done; });
    const Question now = all->open.value(key);
    if (!now.done)
        return DiskAnswer::None;
    all->open.remove(key); // an answer is used once: the next question asks the disk again
    return now.yes ? DiskAnswer::Yes : DiskAnswer::No;
}

constexpr int kFileAnswerMs = 500;

// Whether the disk of `path` answers for that file: its facts and, of a regular file, its beginning (what its type is told by), which
// are then the kernel's to give again at once. True too when it answers that there is no such file. One question at a time per folder:
// the other files of a folder that does not answer are not waited for. `read` is the question itself (a test gives a slow one).
inline bool fileAnswers(const QString &path, int ms = kFileAnswerMs, const std::function<void(const QByteArray &)> &read = {})
{
    if (path.isEmpty())
        return true;
    const std::function<void(const QByteArray &)> asked = read ? read : [](const QByteArray &name) {
        struct stat st {};
        if (::stat(name.constData(), &st) != 0 || !S_ISREG(st.st_mode))
            return;
        const int file = ::open(name.constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
        if (file < 0)
            return;
        QByteArray head(64 * 1024, Qt::Uninitialized);
        [[maybe_unused]] const ssize_t n = ::read(file, head.data(), size_t(head.size()));
        ::close(file);
    };
    // absolutePath() is the name's own, without a look at the disk.
    return askDisk(QFileInfo(path).absolutePath(), ms, [asked, name = QFile::encodeName(path)] {
        asked(name);
        return true;
    }) == DiskAnswer::Yes;
}

} // namespace grassfield::apps
