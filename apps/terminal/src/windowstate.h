// terminal-windows.json: the windows to bring back at the next launch (docs/specs/terminal.md TM6; ADR-0102 section 10). Written while
// windows are open, so the end of the session, a crash or a lost compositor leave it as it was; closing the last window empties
// it. The file is private (0600): it holds folders, and the text of the panes when the person asked for it.
//
// [{width, height, current, tabs: [{name, focus, tree}]}]; a tree is a pane {directory, text?} or a split {direction: "row" or
// "column", ratio, first, second}; focus: the place of the pane with the keyboard, in the tree's order.
#pragma once

#include <QMutex>
#include <QString>
#include <QThreadPool>
#include <QVariantList>

#include <atomic>
#include <optional>

namespace terminal {

class WindowState
{
public:
    explicit WindowState(const QString &file)
        : m_file(file)
    {
        m_writer.setMaxThreadCount(1);
    }
    // Waits for what is still being written.
    ~WindowState();

    // The windows to bring back, each value checked. Every call counts as an attempt until save(): after two that never came to a
    // save (the app fell over while it brought them back) there are none.
    QVariantList load();
    // Writes nothing when nothing has changed since the last time. The write is made on a thread of its own: the disk is asked to have
    // the bytes, which lasts seconds while another program keeps it busy, and no key press waits for that. Of the windows given
    // meanwhile, the last ones are written.
    void save(const QVariantList &windows);
    // Waits for the disk; whether the last write was made.
    bool finish();

    static constexpr int kAttempts = 2;
    static constexpr int kWindows = 32, kTabs = 64, kDepth = 12, kPanes = 256; // panes: of all the windows
    static constexpr qsizetype kTextMax = 512 * 1024; // of one pane
    static constexpr int kTextRows = 20000;           // of one pane: the rows read to find that text (ST-A07)
    static constexpr qint64 kFileMax = 64 * 1024 * 1024;

    static QVariantList clean(const QVariantList &windows, bool texts = true);

private:
    // The file's bytes: without the texts when it would be too large to be read again, none for no window.
    static QByteArray bytesOf(const QVariantList &windows, int attempts);
    // Empty: the file goes.
    bool put(const QByteArray &bytes) const;
    void writeWaiting();

    const QString m_file;
    QByteArray m_written; // the digest of what is in the file, or on its way to it
    QMutex m_lock;        // over the two below
    std::optional<QByteArray> m_waiting;
    bool m_writing = false;
    std::atomic_bool m_failed = false;
    QThreadPool m_writer; // last: gone, with its thread, before the rest
};

} // namespace terminal
