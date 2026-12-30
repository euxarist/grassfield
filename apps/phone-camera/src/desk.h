#pragma once

// What the phone's requests do (docs/specs/phone-camera.md, "The page and its requests"): the page, joining, the camera's pictures, the pages of
// a document. It knows the time by `clock` and tells what happened by `Heard`; no socket and no file but those of Documents.

#include "documents.h"
#include "gate.h"
#include "server.h"

#include <functional>

namespace grassfield::phonecamera {

class PhoneDesk final : public Desk {
public:
    struct Heard {
        // The page was asked for: a phone is on its way, or reads the warning.
        std::function<void()> opened;
        // It joined: "iphone", "ipad", "android" or "other".
        std::function<void(const QString &kind)> joined;
        // A picture of the camera, not read yet. False when this computer had no camera to show the last one in.
        std::function<bool(const QByteArray &jpeg)> frame;
        // The camera was stopped on the phone.
        std::function<void()> rested;
        // The pages that wait here for their document.
        std::function<void(int pages)> pages;
        std::function<void(const QStringList &paths)> written;
        // The person ended it on the phone.
        std::function<void()> left;
    };

    // `page`: the page, with NONCE where a response's own word goes. `use`: "camera" or "documents", what the person asked for here. `computer`:
    // this computer's name, for the phone once it has joined.
    PhoneDesk(const QByteArray &token, const QByteArray &page, const QByteArray &use, const QString &computer, const Documents &documents, Heard heard,
              std::function<qint64()> clock);

    bool admits(const QString &peer) override { return m_gate.admits(peer); }
    Room roomFor(const Request &request) override;
    Answer answer(const Request &request, const QByteArray &body, const QString &peer) override;

    QByteArray over() const { return m_gate.over(m_clock()); }

private:
    Gate m_gate;
    QByteArray m_page;
    QByteArray m_use;
    QString m_computer;
    Documents m_documents;
    Heard m_heard;
    std::function<qint64()> m_clock;
    qint64 m_sequence = -1;
    bool m_opened = false;
};

// What a phone's browser says it runs on.
QString kindOf(const QByteArray &agent);

} // namespace grassfield::phonecamera
