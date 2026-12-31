#pragma once

#include <QCoreApplication>
#include <QString>

#include <KDirLister>
#include <KDirWatch>
#include <KIO/Job>
#include <KIO/ListJob>

// One question per server for a whole session of Files. KIO keeps the password it was given for a job without a window ten seconds, and
// fifteen minutes after its last use for one with a window (docs/specs/system-dialogs.md, the prompter's cache): each folder, copy and new
// folder asked again. Files has no window number a worker could know (Wayland), and any number that is Files' own does: its process number,
// the same for every job of this Files and gone with it.
namespace ServerSession
{
inline void join(KIO::Job *job)
{
    job->addMetaData(QStringLiteral("window-id"), QString::number(QCoreApplication::applicationPid()));
}

// KDirWatch looks every five seconds at each watched folder of a network mount with a stat(), on the thread that draws the windows: a share
// that stopped answering held every window for good, with nobody touching it (stability audit ST-F02, found on the bench). Files updates such
// a folder itself, off that thread (FolderModel::refreshRemote), so KDirWatch only listens there, as it does on a disk. It reads its method
// from the environment when its first watch is made: set for that moment only, not for the programs Files starts. A value the person set stays.
inline void leaveNetworkFoldersToUs()
{
    static const bool done = [] {
        constexpr const char *method = "KDIRWATCH_NFSMETHOD";
        const bool set = !qEnvironmentVariableIsSet(method);
        if (set)
            qputenv(method, "INotify");
        KDirWatch::self();
        if (set)
            qunsetenv(method);
        return true;
    }();
    Q_UNUSED(done)
}

// A lister whose jobs belong to the session too.
class Lister : public KDirLister
{
public:
    using KDirLister::KDirLister;

protected:
    void jobStarted(KIO::ListJob *job) override
    {
        KDirLister::jobStarted(job);
        join(job);
    }
};
} // namespace ServerSession
