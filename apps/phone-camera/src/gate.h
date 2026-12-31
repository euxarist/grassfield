#pragma once

// Who may speak with the program: the one phone that read the code (docs/specs/phone-camera.md, "Who gets in"). No clock and no socket here:
// the time comes with each question.

#include <QByteArray>
#include <QString>

namespace grassfield::phonecamera {

// 32 characters that an address takes as they are (192 bits from the system).
QByteArray randomWord();

// Compared in a time that does not depend on where they differ.
bool sameWord(const QByteArray &a, const QByteArray &b);

class Gate {
public:
    Gate(const QByteArray &token, qint64 now) : m_token(token), m_began(now), m_heard(now) {}

    // What follows "/token" in `target`: "" for the page itself, "frame" for "/token/frame"; a null QByteArray when the token is not in it.
    QByteArray wordOf(const QByteArray &target) const;

    // Whether a connection from `peer` is listened to: everybody until a phone has joined, that phone alone from then on.
    bool admits(const QString &peer) const { return m_peer.isEmpty() || m_peer == peer; }

    // The phone at `peer` asks to join: its session, to send with each request. The first one gets it; that same one gets it again (the page
    // was loaded again) when it shows it; "" for anyone else.
    QByteArray join(const QString &peer, const QByteArray &shown, qint64 now);
    bool holds(const QByteArray &session) const { return !m_session.isEmpty() && sameWord(session, m_session); }
    bool joined() const { return !m_session.isEmpty(); }

    // The phone was heard, at work with `documents` or with the camera.
    void heard(qint64 now, bool documents);

    // Why it is over at `now`: "late" (no phone came), "silent" (the phone went), "long" (the longest time); "" while it is not.
    QByteArray over(qint64 now) const;

private:
    QByteArray m_token;
    QByteArray m_session;
    QString m_peer;
    qint64 m_began;
    qint64 m_heard;
    bool m_documents = false;
};

} // namespace grassfield::phonecamera
