#include "gate.h"

#include "bounds.h"

#include <QRandomGenerator>

#include <array>

namespace grassfield::phonecamera {

QByteArray randomWord()
{
    std::array<quint32, 6> bits{};
    QRandomGenerator::system()->fillRange(bits.data(), qsizetype(bits.size()));
    return QByteArray(reinterpret_cast<const char *>(bits.data()), sizeof bits).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

bool sameWord(const QByteArray &a, const QByteArray &b)
{
    if (a.isEmpty() || a.size() != b.size())
        return false;
    uchar differs = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        differs |= uchar(a.at(i)) ^ uchar(b.at(i));
    return differs == 0;
}

QByteArray Gate::wordOf(const QByteArray &target) const
{
    const qsizetype end = target.indexOf('/', 1);
    if (!target.startsWith('/') || !sameWord(target.mid(1, end < 0 ? -1 : end - 1), m_token))
        return {};
    return end < 0 ? QByteArray("") : target.sliced(end + 1);
}

QByteArray Gate::join(const QString &peer, const QByteArray &shown, qint64 now)
{
    if (!joined()) {
        if (!over(now).isEmpty() || peer.isEmpty())
            return {};
        m_session = randomWord();
        m_peer = peer;
    } else if (!holds(shown)) {
        return {};
    }
    heard(now, m_documents);
    return m_session;
}

void Gate::heard(qint64 now, bool documents)
{
    m_heard = now;
    m_documents = documents;
}

QByteArray Gate::over(qint64 now) const
{
    if (now - m_began > limits::kLongestMs)
        return "long";
    if (!joined())
        return now - m_began > limits::kInviteMs ? "late" : "";
    return now - m_heard > (m_documents ? limits::kSilentDocumentsMs : limits::kSilentCameraMs) ? "silent" : "";
}

} // namespace grassfield::phonecamera
