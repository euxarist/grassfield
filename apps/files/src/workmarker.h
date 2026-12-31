#pragma once

#include <QString>
#include <QStringList>

// Says to the session's end that Files is working (stability audit ST-F01): Log Out, Restart and Shut Down ask every window to
// close and count the windows left, and a copy has none that must stay (its progress window closes with the work going on),
// so the session ended over a copy or a move half done. While an operation runs, Files keeps the file
// $XDG_RUNTIME_DIR/grassfield/files-work.<pid>, locked (flock, exclusive) and holding the titles of what runs, one a line, as the
// progress window words them. packaging/bin/grassfield-session-end reads every files-work.* whose lock is held and asks before it
// ends the session ("Files is still working: Copying 3 items to “Desktop”"); a file nobody locks is what a Files that was
// killed left behind, and says nothing. The file goes when the last operation ends. The folder is the person's own (mode 0700):
// the titles name their files, as the progress window does. Never in a development session.
class WorkMarker
{
public:
    // The real one: under $XDG_RUNTIME_DIR ("" there, or a development session: nothing is written).
    WorkMarker();
    // Tests: the folder that stands in for $XDG_RUNTIME_DIR/grassfield ("" for none).
    explicit WorkMarker(const QString &folder);
    ~WorkMarker();
    WorkMarker(const WorkMarker &) = delete;
    WorkMarker &operator=(const WorkMarker &) = delete;

    // What runs now, by its titles (none: nothing runs, the file goes). Written again only when it changed.
    void set(const QStringList &titles);
    // The file ("" while nothing runs or nothing can be written).
    QString path() const { return m_fd >= 0 ? m_path : QString(); }

    // The file's name in `folder` for the process `pid`.
    static QString fileIn(const QString &folder, qint64 pid);
    // At most this many titles, and this many bytes of each: a notice shows them.
    static constexpr int kMostTitles = 8;
    static constexpr int kMostBytes = 240;

private:
    QString m_folder;
    QString m_path;
    QStringList m_titles;
    int m_fd = -1;
};
