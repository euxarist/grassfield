#include "desk.h"

#include "bounds.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <utility>

namespace grassfield::phonecamera {

namespace {

constexpr char kJson[] = "application/json";

Answer json(const QJsonObject &o, int status = 200)
{
    return {status, kJson, QJsonDocument(o).toJson(QJsonDocument::Compact), {}};
}

} // namespace

QString kindOf(const QByteArray &agent)
{
    if (agent.contains("iPhone"))
        return QStringLiteral("iphone");
    if (agent.contains("iPad"))
        return QStringLiteral("ipad");
    return agent.contains("Android") ? QStringLiteral("android") : QStringLiteral("other");
}

PhoneDesk::PhoneDesk(const QByteArray &token, const QByteArray &page, const QByteArray &use, const QString &computer, const Documents &documents, Heard heard,
                     std::function<qint64()> clock)
    : m_gate(token, clock()), m_page(page), m_use(use), m_computer(computer), m_documents(documents), m_heard(std::move(heard)), m_clock(std::move(clock))
{
}

Desk::Room PhoneDesk::roomFor(const Request &request)
{
    constexpr Room kNothing{-1, 0}, kEmpty{0, 0}, kWord{16, limits::kHeadMs};
    const QByteArray word = m_gate.wordOf(request.target);
    if (word.isNull())
        return kNothing;
    if (!request.post)
        return word.isEmpty() ? kEmpty : kNothing;
    if (word == "join")
        return kEmpty;
    if (!m_gate.holds(request.session))
        return kNothing;
    if (word == "frame")
        return request.type == "image/jpeg" ? Room{limits::kFrameBytes, limits::kFrameMs} : kNothing;
    if (word == "page") {
        if (request.type == "image/jpeg")
            return {limits::kPictureBytes, limits::kPageMs};
        return request.type == "application/pdf" ? Room{limits::kPdfBytes, limits::kPageMs} : kNothing;
    }
    if (word == "finish")
        return kWord;
    return word == "rest" || word == "here" || word == "clear" || word == "leave" ? kEmpty : kNothing;
}

Answer PhoneDesk::answer(const Request &request, const QByteArray &body, const QString &peer)
{
    // The head was judged when it came, and the phone may have joined since, or gone.
    const QByteArray word = m_gate.wordOf(request.target);
    if (word.isNull() || !over().isEmpty())
        return {};
    const qint64 now = m_clock();
    if (!request.post) {
        if (!std::exchange(m_opened, true) && m_heard.opened)
            m_heard.opened();
        Answer page{200, "text/html; charset=utf-8", m_page, randomWord()};
        page.body.replace("NONCE", page.nonce);
        return page;
    }
    if (word == "join") {
        const bool first = !m_gate.joined();
        const QByteArray session = m_gate.join(peer, request.session, now);
        if (session.isEmpty())
            return {409, {}, {}, {}};
        if (first && m_heard.joined)
            m_heard.joined(kindOf(request.agent));
        return json({{QStringLiteral("session"), QString::fromLatin1(session)},
                     {QStringLiteral("use"), QString::fromLatin1(m_use)},
                     {QStringLiteral("computer"), m_computer},
                     {QStringLiteral("pages"), m_documents.pages()}});
    }
    if (!m_gate.holds(request.session))
        return {};

    const bool documents = word == "page" || word == "finish" || word == "clear" || (word == "here" && m_use == "documents");
    m_gate.heard(now, documents);
    if (word == "frame") {
        m_use = "camera";
        // Two pictures are on their way at once: the later one counts, whichever comes first.
        if (request.sequence > m_sequence) {
            m_sequence = request.sequence;
            if (m_heard.frame && !m_heard.frame(body))
                return {503, {}, {}, {}};
        }
        return {204, {}, {}, {}};
    }
    if (word == "rest") {
        // A picture sent before it can still be on its way.
        m_sequence = std::max(m_sequence, request.sequence);
        if (m_heard.rested)
            m_heard.rested();
        return {204, {}, {}, {}};
    }
    if (word == "here")
        return {204, {}, {}, {}};
    if (word == "leave") {
        if (m_heard.left)
            m_heard.left();
        return {204, {}, {}, {}};
    }

    m_use = "documents";
    if (word == "page") {
        switch (m_documents.add(body, request.type == "application/pdf")) {
        case Documents::Taken::NotRead: return {422, {}, {}, {}};
        case Documents::Taken::Full: return {413, {}, {}, {}};
        case Documents::Taken::Yes: break;
        }
    } else if (word == "clear") {
        m_documents.clear();
    } else if (word == "finish") {
        if (m_documents.pages() == 0 || (body != "pdf" && body != "pictures"))
            return {400, {}, {}, {}};
        const QStringList paths = m_documents.finish(body == "pictures", QDateTime::currentDateTime());
        if (!paths.isEmpty() && m_heard.written)
            m_heard.written(paths);
        if (m_documents.pages() > 0)
            return {507, {}, {}, {}};
    }
    if (m_heard.pages)
        m_heard.pages(m_documents.pages());
    return json({{QStringLiteral("pages"), m_documents.pages()}});
}

} // namespace grassfield::phonecamera
