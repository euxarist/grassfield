// CTAPHID (apps/passkeys/src/ctaphid.h): channels, messages in pieces, and every way to get one wrong.
#include "ctaphid.h"

#include <gtest/gtest.h>

#include <random>

using namespace grassfield::passkeys;

namespace {

struct Message {
    std::uint32_t channel = 0;
    std::uint8_t command = 0;
    Bytes body;
    bool operator==(const Message &) const = default;
};

// A browser's side of the wire.
struct Wire {
    std::vector<Report> sent;
    std::vector<Message> requests;
    std::vector<std::uint32_t> cancelled;
    std::uint32_t next = 0x01020304;
    std::uint64_t now = 1000;
    CtapHid hid{{
        .send = [this](const Report &r) { sent.push_back(r); },
        .request = [this](std::uint32_t c, Bytes b) { requests.push_back({c, 0x10, std::move(b)}); },
        .cancel = [this](std::uint32_t c) { cancelled.push_back(c); },
        .random = [this] { return next++; },
    }};

    static std::vector<Report> cut(std::uint32_t channel, std::uint8_t command, const Bytes &body, std::optional<std::size_t> said = std::nullopt)
    {
        std::vector<Report> out;
        const std::size_t length = said.value_or(body.size());
        std::size_t at = 0;
        for (int piece = -1; piece < 0 || at < body.size(); ++piece) {
            Report r{std::uint8_t(channel >> 24), std::uint8_t(channel >> 16), std::uint8_t(channel >> 8), std::uint8_t(channel)};
            std::size_t head = 5;
            if (piece < 0) {
                r[4] = command | 0x80;
                r[5] = std::uint8_t(length >> 8);
                r[6] = std::uint8_t(length);
                head = 7;
            } else {
                r[4] = std::uint8_t(piece);
            }
            for (; head < r.size() && at < body.size(); ++head)
                r[head] = body[at++];
            out.push_back(r);
        }
        return out;
    }

    void write(std::uint32_t channel, std::uint8_t command, const Bytes &body = {}, std::optional<std::size_t> said = std::nullopt)
    {
        for (const Report &r : cut(channel, command, body, said))
            hid.receive(r, now);
    }

    // The next whole message of the device.
    Message read()
    {
        if (sent.empty())
            return {};
        const Report first = sent.front();
        sent.erase(sent.begin());
        Message m;
        m.channel = std::uint32_t(first[0]) << 24 | std::uint32_t(first[1]) << 16 | std::uint32_t(first[2]) << 8 | first[3];
        EXPECT_TRUE(first[4] & 0x80);
        m.command = first[4] & 0x7f;
        const std::size_t length = std::size_t(first[5]) << 8 | first[6];
        m.body.assign(first.begin() + 7, first.end());
        for (std::uint8_t piece = 0; m.body.size() < length; ++piece) {
            EXPECT_FALSE(sent.empty());
            if (sent.empty())
                return {};
            EXPECT_EQ(sent.front()[4], piece);
            EXPECT_TRUE(std::equal(first.begin(), first.begin() + 4, sent.front().begin()));
            m.body.insert(m.body.end(), sent.front().begin() + 5, sent.front().end());
            sent.erase(sent.begin());
        }
        m.body.resize(length);
        return m;
    }

    std::uint32_t open()
    {
        write(CtapHid::kBroadcast, 0x06, {1, 2, 3, 4, 5, 6, 7, 8});
        const Message m = read();
        EXPECT_EQ(m.channel, CtapHid::kBroadcast);
        EXPECT_EQ(m.command, 0x06);
        EXPECT_EQ(m.body.size(), 17u);
        EXPECT_EQ(Bytes(m.body.begin(), m.body.begin() + 8), (Bytes{1, 2, 3, 4, 5, 6, 7, 8}));
        EXPECT_EQ(m.body[12], 2);
        EXPECT_EQ(m.body[16], 0x0c); // CTAP2, no U2F, no light to blink
        return std::uint32_t(m.body[8]) << 24 | std::uint32_t(m.body[9]) << 16 | std::uint32_t(m.body[10]) << 8 | m.body[11];
    }

    Message error(std::uint32_t channel, std::uint8_t code) { return {channel, 0x3f, {code}}; }
};

Bytes counted(std::size_t size)
{
    Bytes b(size);
    for (std::size_t i = 0; i < size; ++i)
        b[i] = std::uint8_t(i * 7);
    return b;
}

} // namespace

TEST(CtapHid, GivesChannelsThatNobodyElseHas)
{
    Wire w;
    w.next = 0;
    const std::uint32_t one = w.open();
    EXPECT_EQ(one, 1u); // 0 is no channel
    w.next = 0xffffffff;
    EXPECT_EQ(w.open(), 2u) << "neither everyone's channel, nor 0, nor one that is given";
}

TEST(CtapHid, PutsAMessageTogetherAndCutsTheAnswer)
{
    Wire w;
    const std::uint32_t channel = w.open();
    for (const std::size_t size : {std::size_t(1), std::size_t(57), std::size_t(58), std::size_t(116), std::size_t(117), CtapHid::kMaxMessage}) {
        const Bytes body = counted(size);
        w.write(channel, 0x10, body);
        ASSERT_EQ(w.requests.size(), 1u) << size;
        EXPECT_EQ(w.requests[0], (Message{channel, 0x10, body}));
        w.requests.clear();
        w.hid.answer(channel, body);
        EXPECT_EQ(w.read(), (Message{channel, 0x10, body}));
        w.hid.answer(channel, body);
        EXPECT_TRUE(w.sent.empty()) << "one answer for one request";
    }
    w.write(channel, 0x01, counted(100));
    EXPECT_EQ(w.read(), (Message{channel, 0x01, counted(100)})) << "ping";
}

TEST(CtapHid, RefusesWhatIsOutOfPlace)
{
    Wire w;
    const std::uint32_t channel = w.open();
    w.write(0x55555555, 0x10, {4});
    EXPECT_EQ(w.read(), w.error(0x55555555, 0x0b)) << "a channel nobody was given";
    w.write(0, 0x10, {4});
    EXPECT_EQ(w.read(), w.error(0, 0x0b));
    w.write(CtapHid::kBroadcast, 0x10, {4});
    EXPECT_EQ(w.read(), w.error(CtapHid::kBroadcast, 0x0b)) << "everyone's channel only gives channels";
    w.write(channel, 0x03, {0, 1});
    EXPECT_EQ(w.read(), w.error(channel, 0x01)) << "U2F";
    w.write(channel, 0x08);
    EXPECT_EQ(w.read(), w.error(channel, 0x01)) << "wink";
    w.write(channel, 0x04, {10});
    EXPECT_EQ(w.read(), w.error(channel, 0x01)) << "lock";
    w.write(channel, 0x10, {});
    EXPECT_EQ(w.read(), w.error(channel, 0x03)) << "an empty request";
    w.write(channel, 0x06, {1, 2, 3});
    EXPECT_EQ(w.read(), w.error(channel, 0x03)) << "INIT with a short number";
    w.hid.receive(Wire::cut(channel, 0x10, counted(57), CtapHid::kMaxMessage + 1)[0], w.now);
    EXPECT_EQ(w.read(), w.error(channel, 0x03)) << "longer than what getInfo says";
    EXPECT_FALSE(w.hid.receiving());
    EXPECT_TRUE(w.requests.empty());
}

TEST(CtapHid, APieceOutOfOrderEndsTheMessage)
{
    Wire w;
    const std::uint32_t channel = w.open();
    const auto pieces = Wire::cut(channel, 0x10, counted(200));
    ASSERT_EQ(pieces.size(), 4u);
    w.hid.receive(pieces[0], w.now);
    w.hid.receive(pieces[2], w.now);
    EXPECT_EQ(w.read(), w.error(channel, 0x04));
    w.hid.receive(pieces[3], w.now);
    EXPECT_TRUE(w.sent.empty()) << "what is left of it is not answered";
    w.hid.receive(pieces[0], w.now);
    w.hid.receive(pieces[0], w.now);
    EXPECT_EQ(w.read(), w.error(channel, 0x04)) << "another first piece in the middle";
    EXPECT_FALSE(w.hid.receiving());
    EXPECT_TRUE(w.requests.empty());
}

TEST(CtapHid, OneMessageAtATime)
{
    Wire w;
    const std::uint32_t one = w.open();
    const std::uint32_t two = w.open();
    const auto pieces = Wire::cut(one, 0x10, counted(100));
    w.hid.receive(pieces[0], w.now);
    w.write(two, 0x10, {4});
    EXPECT_EQ(w.read(), w.error(two, 0x06)) << "busy";
    w.hid.receive(Wire::cut(two, 0x10, counted(100))[1], w.now);
    EXPECT_TRUE(w.sent.empty()) << "a piece of another channel";
    w.hid.receive(pieces[1], w.now);
    ASSERT_EQ(w.requests.size(), 1u) << "the first message is whole all the same";
    EXPECT_EQ(w.requests[0].channel, one);
}

TEST(CtapHid, AHalfMessageEndsAfterHalfASecond)
{
    Wire w;
    const std::uint32_t channel = w.open();
    const auto pieces = Wire::cut(channel, 0x10, counted(200));
    w.hid.receive(pieces[0], w.now);
    w.now += 499;
    w.hid.tick(w.now);
    EXPECT_TRUE(w.hid.receiving());
    w.hid.receive(pieces[1], w.now);
    w.now += 500;
    w.hid.tick(w.now);
    EXPECT_FALSE(w.hid.receiving());
    EXPECT_EQ(w.read(), w.error(channel, 0x05));
    w.hid.receive(pieces[2], w.now);
    EXPECT_TRUE(w.sent.empty());
    EXPECT_TRUE(w.requests.empty());
}

TEST(CtapHid, CancelsOnlyWhatWaitsOnItsOwnChannel)
{
    Wire w;
    const std::uint32_t one = w.open();
    const std::uint32_t two = w.open();
    w.write(one, 0x11);
    EXPECT_TRUE(w.cancelled.empty()) << "nothing waits";
    w.write(one, 0x10, {2});
    w.write(two, 0x11);
    EXPECT_TRUE(w.cancelled.empty()) << "another program's request";
    w.write(one, 0x11);
    EXPECT_EQ(w.cancelled, (std::vector<std::uint32_t>{one}));
    EXPECT_TRUE(w.sent.empty()) << "a cancel has no answer of its own";
    w.hid.answer(one, Bytes{0x2d});
    EXPECT_EQ(w.read(), (Message{one, 0x10, {0x2d}}));
}

TEST(CtapHid, ASecondRequestWaitsForTheFirst)
{
    Wire w;
    const std::uint32_t channel = w.open();
    w.write(channel, 0x10, {2});
    w.write(channel, 0x10, {4});
    EXPECT_EQ(w.read(), w.error(channel, 0x06));
    EXPECT_EQ(w.requests.size(), 1u);
    w.hid.keepAlive(channel, CtapHid::Status::WaitingForPerson);
    EXPECT_EQ(w.read(), (Message{channel, 0x3b, {2}}));
    w.hid.fail(channel, CtapHid::Error::ChannelBusy);
    EXPECT_EQ(w.read(), w.error(channel, 0x06));
    w.hid.keepAlive(channel, CtapHid::Status::WaitingForPerson);
    EXPECT_TRUE(w.sent.empty()) << "answered: nothing keeps it alive";
}

TEST(CtapHid, BeginningAgainDropsTheOldRequest)
{
    Wire w;
    const std::uint32_t channel = w.open();
    w.write(channel, 0x10, {2});
    w.write(channel, 0x06, {8, 7, 6, 5, 4, 3, 2, 1});
    EXPECT_EQ(w.cancelled, (std::vector<std::uint32_t>{channel}));
    const Message m = w.read();
    EXPECT_EQ(m.command, 0x06);
    EXPECT_EQ(m.body[11], channel & 0xff) << "the same channel";
    w.hid.answer(channel, Bytes{0});
    EXPECT_TRUE(w.sent.empty()) << "its answer would pass for the next request's";
}

TEST(CtapHid, KeepsABoundedNumberOfChannels)
{
    Wire w;
    const std::uint32_t first = w.open();
    const std::uint32_t second = w.open();
    w.write(first, 0x10, {2}); // waits: the oldest one that waits for nothing goes instead
    for (std::size_t i = 2; i <= CtapHid::kMaxChannels; ++i)
        w.open();
    w.write(second, 0x01, {1});
    EXPECT_EQ(w.read(), w.error(second, 0x0b));
    w.write(first, 0x01, {1});
    EXPECT_EQ(w.read(), (Message{first, 0x01, {1}}));
    w.hid.reset();
    w.write(first, 0x01, {1});
    EXPECT_EQ(w.read(), w.error(first, 0x0b)) << "nobody has the device open: every channel is over";
}

TEST(CtapHid, HostileReports)
{
    std::mt19937 random(8);
    Wire w;
    const std::uint32_t channel = w.open();
    for (int round = 0; round < 200000; ++round) {
        Report r;
        for (auto &byte : r)
            byte = std::uint8_t(random());
        if (random() % 4) {
            for (int i = 0; i < 4; ++i)
                r[i] = random() % 8 == 0 ? 0xff : std::uint8_t(channel >> (24 - 8 * i));
            r[4] = std::uint8_t(random() % 3 ? 0x80 | (random() % 0x12) : random() % 8);
            r[5] = std::uint8_t(random() % 17);
        }
        w.now += random() % 200;
        w.hid.receive(r, w.now);
        if (random() % 3 == 0)
            w.hid.answer(channel, counted(random() % 300));
        if (random() % 1000 == 0)
            w.hid.reset();
        w.sent.clear();
        for (const Message &m : w.requests) {
            EXPECT_FALSE(m.body.empty());
            EXPECT_LE(m.body.size(), CtapHid::kMaxMessage);
        }
        w.requests.clear();
    }
}
