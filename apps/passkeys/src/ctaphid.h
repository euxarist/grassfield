// CTAPHID: the messages of a security key cut into reports of 64 bytes (FIDO CTAP 2.0, section 8.1; docs/specs/passkeys.md). This side is the key's.
// One message is put together at a time, in a buffer of fixed bounds; every report comes from whatever program opened the device, so
// nothing in it is believed.
#pragma once

#include "cbor.h"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <set>

namespace grassfield::passkeys {

inline constexpr std::size_t kReportSize = 64;
using Report = std::array<std::uint8_t, kReportSize>;

class CtapHid
{
public:
    // The errors of the frame itself.
    enum class Error : std::uint8_t { InvalidCommand = 0x01, InvalidLength = 0x03, InvalidSequence = 0x04, Timeout = 0x05, ChannelBusy = 0x06, InvalidChannel = 0x0b };
    enum class Status : std::uint8_t { Processing = 1, WaitingForPerson = 2 };

    struct Host {
        std::function<void(const Report &)> send;
        // A CTAP2 request, whole. Answered with answer() or fail(), once.
        std::function<void(std::uint32_t channel, Bytes request)> request;
        // The program gave up its request, or began again on the same channel.
        std::function<void(std::uint32_t channel)> cancel;
        std::function<std::uint32_t()> random;
    };

    // What getInfo tells a program (maxMsgSize).
    static constexpr std::size_t kMaxMessage = 4096;
    static constexpr std::uint64_t kMessageTimeoutMs = 500;
    static constexpr std::size_t kMaxChannels = 64;
    static constexpr std::uint32_t kBroadcast = 0xffffffff;

    explicit CtapHid(Host host);

    void receive(const Report &report, std::uint64_t now);
    // A message left half sent.
    void tick(std::uint64_t now);
    bool receiving() const { return m_message.has_value(); }

    void answer(std::uint32_t channel, ByteView body);
    void fail(std::uint32_t channel, Error error); // the same, with an error of the frame
    void keepAlive(std::uint32_t channel, Status status);

    // Nobody has the device open any more.
    void reset();

private:
    enum Command : std::uint8_t { Ping = 0x01, Msg = 0x03, Init = 0x06, Cbor = 0x10, Cancel = 0x11, KeepAlive = 0x3b, ErrorReply = 0x3f };

    struct Message {
        std::uint32_t channel = 0;
        std::uint8_t command = 0;
        std::size_t length = 0;
        std::uint8_t sequence = 0;
        std::uint64_t at = 0;
        Bytes data;
    };

    void complete();
    void open(std::uint32_t channel, const Bytes &nonce);
    void error(std::uint32_t channel, Error error);
    void send(std::uint32_t channel, std::uint8_t command, ByteView body);
    bool known(std::uint32_t channel) const;

    Host m_host;
    std::optional<Message> m_message;
    std::deque<std::uint32_t> m_channels; // the oldest first
    std::set<std::uint32_t> m_waiting;    // their request has no answer yet
};

} // namespace grassfield::passkeys
