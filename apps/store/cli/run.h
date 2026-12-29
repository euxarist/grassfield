// What `grassland` starts to change something (docs/specs/grassland.md GL5, GL16, GL17, GL21): the root program through sudo, in the person's
// terminal, with its progress read from the files it writes; a program of the person's own in the same terminal; Omarchy's update lock.
// In a dev session no sudo runs but the one GRASSFIELD_STORE_SUDO names (GL10, storeenv.h).
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace grassfield::land {

// While one lives, Ctrl+C is noted instead of ending this program: what runs decides (a download stops, a change goes on).
class Interrupts
{
public:
    Interrupts();
    ~Interrupts();
    static bool asked() { return times() > 0; }
    static int times();

private:
    void (*m_former)(int);
};

// Runs a program in the terminal, with its input and its output, and waits for it; `tick` is called several times a second. Its exit
// code (128 + the signal that ended it), -1 when it could not start.
int runHere(const QString &program, const QStringList &args, const std::function<void()> &tick = {});

// Omarchy's update lock, held for as long as this lives, as the Store does: an update does not start in the middle.
class UpdateLock
{
public:
    UpdateLock() = default;
    ~UpdateLock();
    UpdateLock(const UpdateLock &) = delete;
    UpdateLock &operator=(const UpdateLock &) = delete;
    // Waits up to a minute for the lock and for pacman's, and says so; false when something else still runs, or when an installation that was cut
    // left its lock, which no wait ends. The reason is said, or written to `why`.
    bool take(QString *why = nullptr);
    void release();

private:
    int m_fd = -1;
};

// The same wait, before a plan is read: nothing is held while a person reads it.
bool waitForOthers(QString *why = nullptr);

// A pacman that runs now, by its name: what it holds open is root's to see.
bool pacmanRuns();

struct HelperWork {
    QString verb;        // install, download, reinstall, remove, swap, mark-user, mark-dependency, clean, clean-all, unlock
    QStringList names;
    qint64 download = 0; // bytes the plan downloads, for the share
    QStringList counted; // the packages pacman's log will name, for the progress
};
struct HelperEnd {
    bool ran = false;    // false: sudo did not start it (a wrong password, no right): nothing changed
    int code = -1;       // the root program's
    bool changed = false; // pacman had begun to change packages
    bool stopped = false; // Ctrl+C at sudo's question: it did not run
    QString log;         // its messages and pacman's
    QString file;        // where they are
    bool ok() const { return ran && code == 0; }
};
// Asks for the password when sudo wants it, then runs and follows the root program. The caller holds the update lock.
HelperEnd runHelper(const HelperWork &work);
// What went wrong, said in the person's language; the exit code of GL6 (0 when nothing did).
int sayHelperEnd(const HelperEnd &end);

// Whether the command that runs changed something already: from then on nothing says that nothing was changed, and its end by Ctrl+C is 1, not
// 130 (GL6). runHelper notes the root program's changes; the others are noted where they are made.
bool changedAlready();
void noteChange(bool changed = true); // false: a command starts
// "Nothing was changed.", or "What was done before that stays."
QString stateText();

// Drops sudo's ticket of this terminal: what other people wrote never runs beside a password given a moment ago.
void forgetSudo();

// pacman's own words about a failure, from its output: the "error:" lines and the ":: … conflict" ones, five at most.
QStringList pacmanErrors(const QString &log);

} // namespace grassfield::land
