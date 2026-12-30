// grassfield-clipboard-helper --insert (docs/specs/clipboard.md, ES-7): one glyph lent to the clipboard for one paste, then what was there
// before given back. The shell (shell/services/Emoji.qml) sends the paste's keys; this process knows when the window has read the
// glyph, which no fixed delay can (a busy application reads it seconds later). It runs whether the history is on or off, keeps nothing
// on the disk, and never reads a copy marked as a password.
//
// grassfield-clipboard-helper --address (docs/specs/connect.md CN-25): the clipboard lent the other way, to one copy that Grassfield asks a
// browser for, the address of its page. The shell sends that window its own keys (the address, copy); this process reads the copy they make, only
// when that window's process wrote it, and gives back what was there before. Every other copy is the person's and stays. A private window marks what
// is copied in it as a password: its address is not read, only who wrote that mark.
#pragma once

#include "wlclient.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>

class QSocketNotifier;

class Insertion : public QObject
{
public:
    // How long the copy that is on the clipboard may take to hand its data over, before the glyph is offered.
    static constexpr int kKeepReadMs = 1500;
    // The same before a page's address is asked for: nobody waits for a paste, and the copy may be that busy browser's own.
    static constexpr int kKeepForPageMs = 4000;
    // What is kept to be given back, all types together.
    static constexpr qint64 kKeepBytes = 32LL * 1024 * 1024;
    // After the last read of the glyph: a window may read it once more (another type, the same one again).
    static constexpr int kQuietMs = 500;
    // How long the glyph waits for the keys: the shell answers sooner, whatever becomes of the window.
    static constexpr int kKeysMs = 10000;
    // How long a window may take to read it after the keys.
    static constexpr int kUnreadMs = 10000;
    // How long a browser may take to copy its page's address after the keys.
    static constexpr int kCopyMs = 6000;
    // And to hand it over, when it came just before that time is over.
    static constexpr int kReadMs = 3000;
    // The shell asks for that copy again while none comes ("AGAIN"), and a busy browser may then make several, one right after the other: how
    // long the loan goes on after each while some are still to come. Once the former copy is given back, nothing is taken back any more.
    static constexpr int kMoreMs = 800;
    // And after the last: the shell may be asking once more at that very moment, before it reads "COPIED".
    static constexpr int kLastMs = 100;
    static constexpr qsizetype kAddressBytes = 4096;

    using Output = std::function<void(const QByteArray &line)>;
    using Quit = std::function<void(int code)>;

    // `glyph` "": the address of a page is asked for instead.
    Insertion(QByteArray display, QString glyph, Output output, Quit quit, QObject *parent = nullptr);
    ~Insertion() override;

    // 0 when it runs, else the exit code (1: no display, 3: an unsupported compositor, 4: the session is locked).
    int start();
    // Reads the shell's lines that have come (command()): done before a read of the glyph is judged, for on a busy computer the window's
    // read and the line that names the window arrive together.
    std::function<void()> readCommands;
    // "SENT <pid>": the paste's keys are being sent to a window of that process (0 or absent: not known); "SENT <pid> x11": an X11 window,
    // for which the compositor reads and writes. "AGAIN": the browser is asked for its copy once more. "CANCEL": there will be no paste.
    void command(const QByteArray &line);
    // The shell is gone: the former copy is given back and stays served.
    void shellGone();

private:
    enum class State { Keeping, Taking, Lent, Reading, GivenBack };
    struct Writer;

    void selection(WaylandClipboard::Offer *offer);
    void readNext();
    void readable();
    void readEnded(bool whole);
    void copied(WaylandClipboard::Offer *offer);
    void addressRead(bool whole);
    void answered(const QByteArray &outcome);
    void over();
    bool lend();
    void leaveCopy();
    bool letGo();
    bool byWindow() const;
    void take();
    void send(const QByteArray &mime, int fd);
    void giveBack(const QByteArray &outcome);
    void closeWriter(Writer *w);
    // Whether the process that reads what is written to `fd` is the window's (or the compositor, which reads for an X11 window).
    bool askedByWindow(int fd) const;

    QByteArray m_display;
    QString m_glyph;
    Output m_output;
    Quit m_quit;
    WaylandClipboard *m_wl = nullptr;
    State m_state = State::Keeping;

    // The former copy: its types still to read, the one being read, what was read.
    WaylandClipboard::Offer *m_offer = nullptr;
    QList<QByteArray> m_toRead;
    QByteArray m_type;
    QByteArray m_bytes;
    int m_fd = -1;
    qint64 m_writer = 0; // who wrote the address, 0 not known; -1: more than one, or one that was not known
    bool m_x11 = false;
    bool m_unwanted = false; // the browser's copy is on its way, and nobody waits for its address any more
    bool m_text = false; // what is being read is the copy's text
    bool m_secret = false; // the copy is marked as a password: only who wrote that mark is read
    bool m_came = false; // one of them came
    bool m_late = false; // the last one is waited for past the time
    QByteArray m_outcome; // the browser's answer, "ADDRESS <address>" or the reason, while others may still come
    int m_toCome = 0; // the copies asked for that did not come
    QTimer m_more; // runs for kMoreMs after each while some are to come, for kLastMs after the last
    QSocketNotifier *m_notifier = nullptr;
    QList<QPair<QByteArray, QByteArray>> m_kept;
    qint64 m_keptBytes = 0;
    QTimer m_keepDeadline;

    bool m_sent = false;
    // The processes whose read is the window's; m_window 0: not known, any read is.
    qint64 m_window = 0;
    qint64 m_compositor = 0;
    bool m_read = false;
    QTimer m_quiet;
    QTimer m_unread;
    QList<Writer *> m_writers;
};
