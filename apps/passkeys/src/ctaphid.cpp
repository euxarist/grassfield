#include "ctaphid.h"

#include <algorithm>

namespace grassfield::passkeys {

namespace {

constexpr std::size_t kFirst = kReportSize - 7; // the bytes a first report carries
constexpr std::size_t kNext = kReportSize - 5;  // and each one after it
constexpr std::uint8_t kFirstMark = 0x80;

std::uint32_t channelOf(const Report &r)
{
    return std::uint32_t(r[0]) << 24 | std::uint32_t(r[1]) << 16 | std::uint32_t(r[2]) << 8 | r[3];
}

void putChannel(std::uint8_t *at, std::uint32_t channel)
{
    for (int i = 0; i < 4; ++i)
        at[i] = std::uint8_t(channel >> (24 - 8 * i));
}

} // namespace

CtapHid::CtapHid(Host host)
    : m_host(std::move(host))
{
}

bool CtapHid::known(std::uint32_t channel) const
{
    return std::find(m_channels.begin(), m_channels.end(), channel) != m_channels.end();
}

void CtapHid::receive(const Report &report, std::uint64_t now)
{
    tick(now);
    const std::uint32_t channel = channelOf(report);
    if (!(report[4] & kFirstMark)) {
        // The next piece. One that belongs to nothing gets no answer: it may be the end of a message already refused.
        if (!m_message || m_message->channel != channel)
            return;
        if (report[4] != m_message->sequence) {
            m_message.reset();
            error(channel, Error::InvalidSequence);
            return;
        }
        const std::size_t size = std::min(kNext, m_message->length - m_message->data.size());
        m_message->data.insert(m_message->data.end(), report.begin() + 5, report.begin() + 5 + long(size));
        ++m_message->sequence;
        m_message->at = now;
        if (m_message->data.size() == m_message->length)
            complete();
        return;
    }

    const std::uint8_t command = report[4] & ~kFirstMark;
    const std::size_t length = std::size_t(report[5]) << 8 | report[6];
    // The channel everyone shares only gives channels.
    if (channel == kBroadcast ? command != Init : !known(channel)) {
        error(channel, Error::InvalidChannel);
        return;
    }
    if (m_message && m_message->channel != channel) {
        error(channel, Error::ChannelBusy);
        return;
    }
    if (m_message) {
        // INIT begins again; anything else in the middle of a message is out of order.
        m_message.reset();
        if (command != Init) {
            error(channel, Error::InvalidSequence);
            return;
        }
    }
    if (length > kMaxMessage || (command == Init && length != 8) || (command == Cancel && length != 0)) {
        error(channel, Error::InvalidLength);
        return;
    }
    Message message{channel, command, length, 0, now, {}};
    message.data.assign(report.begin() + 7, report.begin() + 7 + long(std::min(kFirst, length)));
    m_message = std::move(message);
    if (m_message->data.size() == length)
        complete();
}

void CtapHid::tick(std::uint64_t now)
{
    if (!m_message || now - m_message->at < kMessageTimeoutMs)
        return;
    const std::uint32_t channel = m_message->channel;
    m_message.reset();
    error(channel, Error::Timeout);
}

void CtapHid::complete()
{
    const Message message = std::move(*m_message);
    m_message.reset();
    switch (message.command) {
    case Init:
        open(message.channel, message.data);
        return;
    case Ping:
        send(message.channel, Ping, message.data);
        return;
    case Cancel:
        // Never answered itself: the request it stops is.
        if (m_waiting.contains(message.channel))
            m_host.cancel(message.channel);
        return;
    case Cbor:
        if (m_waiting.contains(message.channel)) {
            error(message.channel, Error::ChannelBusy); // the first request still waits
            return;
        }
        if (message.data.empty()) {
            error(message.channel, Error::InvalidLength);
            return;
        }
        m_waiting.insert(message.channel);
        m_host.request(message.channel, message.data);
        return;
    default:
        // Msg among them: the older protocol (U2F) signs without verifying the person.
        error(message.channel, Error::InvalidCommand);
    }
}

void CtapHid::open(std::uint32_t channel, const Bytes &nonce)
{
    std::uint32_t given = channel;
    if (channel == kBroadcast) {
        do {
            given = m_host.random();
        } while (given == 0 || given == kBroadcast || known(given));
        if (m_channels.size() == kMaxChannels) {
            // The oldest one that waits for nothing, else the oldest.
            auto oldest = std::find_if(m_channels.begin(), m_channels.end(), [this](std::uint32_t c) { return !m_waiting.contains(c); });
            if (oldest == m_channels.end())
                oldest = m_channels.begin();
            const std::uint32_t gone = *oldest;
            m_channels.erase(oldest);
            if (m_waiting.erase(gone) > 0)
                m_host.cancel(gone);
        }
        m_channels.push_back(given);
    } else if (m_waiting.erase(channel) > 0) {
        // The program begins again: its request is over, and gets no answer, which would be read as this one's.
        m_host.cancel(channel);
    }
    Bytes body = nonce;
    body.resize(17);
    putChannel(&body[8], given);
    body[12] = 2; // the protocol's version
    body[13] = body[14] = body[15] = 0; // the device's: nothing to tell
    body[16] = 0x04 | 0x08; // speaks CTAP2, and not U2F
    send(channel, Init, body);
}

void CtapHid::answer(std::uint32_t channel, ByteView body)
{
    if (m_waiting.erase(channel) > 0)
        send(channel, Cbor, body);
}

void CtapHid::fail(std::uint32_t channel, Error error)
{
    if (m_waiting.erase(channel) > 0)
        this->error(channel, error);
}

void CtapHid::error(std::uint32_t channel, Error error)
{
    send(channel, ErrorReply, std::array{std::uint8_t(error)});
}

void CtapHid::keepAlive(std::uint32_t channel, Status status)
{
    if (m_waiting.contains(channel))
        send(channel, KeepAlive, std::array{std::uint8_t(status)});
}

void CtapHid::reset()
{
    m_message.reset();
    m_channels.clear();
    m_waiting.clear();
}

void CtapHid::send(std::uint32_t channel, std::uint8_t command, ByteView body)
{
    Report report{};
    putChannel(report.data(), channel);
    report[4] = command | kFirstMark;
    report[5] = std::uint8_t(body.size() >> 8);
    report[6] = std::uint8_t(body.size());
    std::size_t at = std::min(kFirst, body.size());
    std::copy_n(body.begin(), at, report.begin() + 7);
    m_host.send(report);
    for (std::uint8_t sequence = 0; at < body.size(); ++sequence) {
        report.fill(0);
        putChannel(report.data(), channel);
        report[4] = sequence;
        const std::size_t size = std::min(kNext, body.size() - at);
        std::copy_n(body.begin() + long(at), size, report.begin() + 5);
        at += size;
        m_host.send(report);
    }
}

} // namespace grassfield::passkeys
