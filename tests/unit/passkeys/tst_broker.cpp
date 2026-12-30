// The broker (apps/passkeys/broker/broker.h) between a pretend client and a pretend /dev/uhid: only FIDO reports pass, one way and the other, and only
// while the person is the one on the screen.
#include "broker.h"
#include "wire.h"

#include <gtest/gtest.h>

#include <atomic>
#include <cstring>
#include <future>
#include <vector>

#include <linux/input.h>
#include <linux/uhid.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

using namespace grassfield::passkeys;
using namespace grassfield::passkeys::broker;

namespace {

struct World {
    int client[2] = {-1, -1}; // [0] the test's end
    int uhid[2] = {-1, -1};
    int sessions = -1;
    std::atomic<bool> active = true;
    std::atomic<int> flushed = 0;
    std::future<End> end;

    World()
    {
        EXPECT_EQ(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, client), 0);
        EXPECT_EQ(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, uhid), 0);
        sessions = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    }
    ~World()
    {
        ::shutdown(client[0], SHUT_RDWR);
        if (end.valid())
            end.wait();
        for (const int fd : {client[0], client[1], uhid[0], uhid[1], sessions})
            ::close(fd);
    }

    void start()
    {
        end = std::async(std::launch::async, [this] {
            return serve(client[1], uhid[1],
                         {sessions,
                          [this] {
                              eventfd_t n;
                              ::eventfd_read(sessions, &n);
                              ++flushed;
                          },
                          [this] { return active.load(); }});
        });
    }

    End ended()
    {
        if (end.wait_for(std::chrono::seconds(5)) != std::future_status::ready) {
            ADD_FAILURE() << "the broker still serves";
            ::shutdown(client[0], SHUT_RDWR);
        }
        return end.get();
    }

    // What comes within `ms`; nothing when nothing does.
    static std::vector<std::uint8_t> receive(int fd, int ms = 5000)
    {
        pollfd p{fd, POLLIN, 0};
        std::vector<std::uint8_t> data(sizeof(uhid_event) + 1);
        if (::poll(&p, 1, ms) != 1)
            return {};
        const ssize_t size = ::recv(fd, data.data(), data.size(), 0);
        data.resize(size > 0 ? std::size_t(size) : 0);
        return data;
    }

    uhid_event toKernel(int ms = 5000)
    {
        const auto data = receive(uhid[0], ms);
        uhid_event event{};
        event.type = 0xffffffff;
        if (data.size() == sizeof event)
            std::memcpy(&event, data.data(), sizeof event);
        return event;
    }

    void fromKernel(const uhid_event &event) { EXPECT_EQ(::send(uhid[0], &event, sizeof event, 0), ssize_t(sizeof event)); }
    void fromClient(const std::vector<std::uint8_t> &packet) { EXPECT_EQ(::send(client[0], packet.data(), packet.size(), 0), ssize_t(packet.size())); }

    // The device made and said to be ready.
    void ready()
    {
        start();
        EXPECT_EQ(toKernel().type, unsigned(UHID_CREATE2));
        EXPECT_EQ(receive(client[0]), std::vector{std::uint8_t(Notice::Ready)});
    }

    // Nothing more reaches the kernel's side, nor the client's.
    void quiet()
    {
        EXPECT_TRUE(receive(uhid[0], 100).empty());
        EXPECT_TRUE(receive(client[0], 0).empty());
    }
};

uhid_event output(std::size_t size, std::uint8_t first = 0, std::uint8_t type = UHID_OUTPUT_REPORT)
{
    uhid_event event{};
    event.type = UHID_OUTPUT;
    event.u.output.size = std::uint16_t(size);
    event.u.output.rtype = type;
    for (std::size_t i = 0; i < std::min(size, std::size_t(UHID_DATA_MAX)); ++i)
        event.u.output.data[i] = std::uint8_t(i);
    event.u.output.data[0] = first;
    return event;
}

// A packet of one report with a descriptor in it: 0, or why it is not sent.
int give(int to, int descriptor)
{
    std::vector<std::uint8_t> report(64, 1);
    iovec data{report.data(), report.size()};
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))]{};
    msghdr message{};
    message.msg_iov = &data;
    message.msg_iovlen = 1;
    message.msg_control = control;
    message.msg_controllen = sizeof control;
    cmsghdr *c = CMSG_FIRSTHDR(&message);
    c->cmsg_level = SOL_SOCKET;
    c->cmsg_type = SCM_RIGHTS;
    c->cmsg_len = CMSG_LEN(sizeof(int));
    std::memcpy(CMSG_DATA(c), &descriptor, sizeof(int));
    return ::sendmsg(to, &message, MSG_NOSIGNAL) == 64 ? 0 : errno;
}

// Linux 6.16 and later.
bool kernelCanRefuse(int socket)
{
    int value = 0;
    socklen_t size = sizeof value;
    return ::getsockopt(socket, SOL_SOCKET, SO_PASSRIGHTS, &value, &size) == 0;
}

} // namespace

TEST(Broker, MakesOneDeviceThatIsOnlyASecurityKey)
{
    World w;
    w.start();
    const uhid_event event = w.toKernel();
    ASSERT_EQ(event.type, unsigned(UHID_CREATE2));
    const uhid_create2_req &d = event.u.create2;
    EXPECT_STREQ(reinterpret_cast<const char *>(d.name), "Grassfield Passkeys");
    EXPECT_EQ(d.phys[0], 0);
    EXPECT_EQ(d.uniq[0], 0);
    EXPECT_EQ(d.bus, BUS_VIRTUAL);
    EXPECT_EQ(d.vendor, 0u);
    EXPECT_EQ(d.product, 0u);
    ASSERT_EQ(d.rd_size, kDescriptor.size());
    EXPECT_EQ(std::memcmp(d.rd_data, kDescriptor.data(), kDescriptor.size()), 0);

    // Read as the kernel reads it: one usage page in the whole descriptor, FIDO's; no numbered report, no feature report, one collection.
    int pages = 0, collections = 0;
    for (std::size_t i = 0; i < kDescriptor.size();) {
        const std::uint8_t item = kDescriptor[i];
        const std::size_t size = (item & 3) == 3 ? 4 : item & 3;
        std::uint32_t value = 0;
        for (std::size_t k = 0; k < size; ++k)
            value |= std::uint32_t(kDescriptor[i + 1 + k]) << (8 * k);
        switch (item & 0xfc) {
        case 0x04:
            ++pages;
            EXPECT_EQ(value, 0xf1d0u);
            break;
        case 0xa0:
            ++collections;
            break;
        case 0x74:
            EXPECT_EQ(value, 8u);
            break;
        case 0x94:
            EXPECT_EQ(value, 64u);
            break;
        case 0x84:
            ADD_FAILURE() << "a report number";
            break;
        case 0xb0:
            ADD_FAILURE() << "a feature report";
            break;
        default:
            break;
        }
        i += 1 + size;
    }
    EXPECT_EQ(pages, 1);
    EXPECT_EQ(collections, 1);
}

TEST(Broker, PassesReportsBothWaysAsTheyAre)
{
    World w;
    w.ready();
    std::vector<std::uint8_t> report(64);
    for (std::size_t i = 0; i < report.size(); ++i)
        report[i] = std::uint8_t(200 - i);
    w.fromClient(report);
    const uhid_event in = w.toKernel();
    ASSERT_EQ(in.type, unsigned(UHID_INPUT2));
    ASSERT_EQ(in.u.input2.size, 64);
    EXPECT_EQ(std::memcmp(in.u.input2.data, report.data(), 64), 0);

    w.fromKernel(output(65));
    const auto out = World::receive(w.client[0]);
    ASSERT_EQ(out.size(), 64u);
    for (std::size_t i = 0; i < out.size(); ++i)
        EXPECT_EQ(out[i], i + 1);
    w.quiet();
}

// Every size but one: the link ends, and the kernel hears nothing of it.
TEST(Broker, AClientThatSendsAnythingElseIsLetGo)
{
    for (const std::size_t size : {std::size_t(1), std::size_t(8), std::size_t(63), std::size_t(65), std::size_t(128), sizeof(uhid_event)}) {
        World w;
        w.ready();
        // As if it could speak to the kernel itself: a keyboard made with UHID_CREATE2.
        uhid_event keyboard{};
        keyboard.type = UHID_CREATE2;
        std::vector<std::uint8_t> packet(size, 0x5a);
        std::memcpy(packet.data(), &keyboard, std::min(size, sizeof keyboard));
        w.fromClient(packet);
        EXPECT_EQ(w.ended(), End::ClientBroke) << size;
        w.quiet();
    }
}

TEST(Broker, ADescriptorIsRefusedToWhoSendsIt)
{
    World w;
    if (!kernelCanRefuse(w.client[1]))
        GTEST_SKIP() << "this kernel has no SO_PASSRIGHTS";
    w.ready();
    EXPECT_EQ(give(w.client[0], STDERR_FILENO), EPERM);
    w.quiet();
    w.fromClient(std::vector<std::uint8_t>(64, 1));
    EXPECT_EQ(w.toKernel().type, unsigned(UHID_INPUT2)) << "the link goes on";
}

// What the unit counts on (AcceptFileDescriptors=no, set by systemd on the socket that listens): it holds for a client before anybody has
// taken its connection, so before the broker runs.
TEST(Broker, TheSocketThatListensRefusesForEveryClient)
{
    const int listener = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    const int client = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (!kernelCanRefuse(listener)) {
        ::close(listener);
        ::close(client);
        GTEST_SKIP() << "this kernel has no SO_PASSRIGHTS";
    }
    const int no = 0;
    ASSERT_EQ(::setsockopt(listener, SOL_SOCKET, SO_PASSRIGHTS, &no, sizeof no), 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX; // and no name: the kernel gives one
    ASSERT_EQ(::bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(sa_family_t)), 0);
    ASSERT_EQ(::listen(listener, 1), 0);
    socklen_t size = sizeof address;
    ASSERT_EQ(::getsockname(listener, reinterpret_cast<sockaddr *>(&address), &size), 0);
    ASSERT_EQ(::connect(client, reinterpret_cast<const sockaddr *>(&address), size), 0);
    EXPECT_EQ(give(client, STDERR_FILENO), EPERM) << "before accept";
    const int accepted = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
    ASSERT_GE(accepted, 0);
    EXPECT_EQ(give(client, STDERR_FILENO), EPERM);
    for (const int fd : {listener, client, accepted})
        ::close(fd);
}

TEST(Broker, WhatIsNoReportOfThisDeviceIsNotPassedOn)
{
    World w;
    w.ready();
    w.fromKernel(output(64)); // too short
    w.fromKernel(output(66)); // too long
    w.fromKernel(output(4096));
    w.fromKernel(output(0));
    w.fromKernel(output(65, 1)); // another report's number
    w.fromKernel(output(65, 0, UHID_FEATURE_REPORT));
    uhid_event lie = output(65);
    lie.u.output.size = 0xffff; // more than there is room for
    w.fromKernel(lie);
    uhid_event other{};
    for (const unsigned type : {unsigned(UHID_START), unsigned(UHID_STOP), 4000u}) {
        other.type = type;
        w.fromKernel(other);
    }
    w.quiet();
    w.fromKernel(output(65));
    EXPECT_EQ(World::receive(w.client[0]).size(), 64u) << "it still serves";
}

TEST(Broker, AnswersFeatureReportsItselfWithNo)
{
    World w;
    w.ready();
    uhid_event ask{};
    ask.type = UHID_GET_REPORT;
    ask.u.get_report.id = 77;
    w.fromKernel(ask);
    uhid_event no = w.toKernel();
    ASSERT_EQ(no.type, unsigned(UHID_GET_REPORT_REPLY));
    EXPECT_EQ(no.u.get_report_reply.id, 77u);
    EXPECT_EQ(no.u.get_report_reply.err, EIO);
    EXPECT_EQ(no.u.get_report_reply.size, 0);
    ask = {};
    ask.type = UHID_SET_REPORT;
    ask.u.set_report.id = 78;
    ask.u.set_report.size = 65;
    w.fromKernel(ask);
    no = w.toKernel();
    ASSERT_EQ(no.type, unsigned(UHID_SET_REPORT_REPLY));
    EXPECT_EQ(no.u.set_report_reply.id, 78u);
    EXPECT_EQ(no.u.set_report_reply.err, EIO);
    w.quiet();
}

TEST(Broker, SaysWhenTheDeviceIsOpenedAndClosed)
{
    World w;
    w.ready();
    uhid_event event{};
    event.type = UHID_OPEN;
    w.fromKernel(event);
    EXPECT_EQ(World::receive(w.client[0]), std::vector{std::uint8_t(Notice::Opened)});
    event.type = UHID_CLOSE;
    w.fromKernel(event);
    EXPECT_EQ(World::receive(w.client[0]), std::vector{std::uint8_t(Notice::Closed)});
}

TEST(Broker, MakesNothingForAPersonWhoIsNotOnTheScreen)
{
    World w;
    w.active = false;
    w.start();
    EXPECT_EQ(w.ended(), End::NotActive);
    w.quiet();
}

TEST(Broker, EndsWhenAnotherSessionComesToTheScreen)
{
    World w;
    w.ready();
    ASSERT_EQ(::eventfd_write(w.sessions, 1), 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_EQ(w.flushed, 1);
    w.fromKernel(output(65));
    EXPECT_EQ(World::receive(w.client[0]).size(), 64u) << "a change that leaves this person on the screen";
    w.active = false;
    ASSERT_EQ(::eventfd_write(w.sessions, 1), 0);
    EXPECT_EQ(w.ended(), End::NotActive);
}

// The report comes before the news of the change: it does not pass either.
TEST(Broker, NoReportPassesOnceThePersonLeftTheScreen)
{
    for (const bool fromBrowser : {true, false}) {
        World w;
        w.ready();
        w.active = false;
        if (fromBrowser)
            w.fromKernel(output(65));
        else
            w.fromClient(std::vector<std::uint8_t>(64, 1));
        EXPECT_EQ(w.ended(), End::NotActive);
        w.quiet();
    }
}

TEST(Broker, EndsWithItsClientAndWithItsDevice)
{
    {
        World w;
        w.ready();
        ::shutdown(w.client[0], SHUT_RDWR);
        EXPECT_EQ(w.ended(), End::ClientGone);
    }
    World w;
    w.ready();
    ::shutdown(w.uhid[0], SHUT_RDWR);
    EXPECT_EQ(w.ended(), End::DeviceFailed);
}

// A client that never reads: the broker does not wait for it, and keeps nothing for it.
TEST(Broker, AClientThatDoesNotReadIsLetGo)
{
    World w;
    w.ready();
    const uhid_event event = output(65);
    for (int i = 0; i < 100000 && w.end.wait_for(std::chrono::seconds(0)) != std::future_status::ready; ++i)
        ::send(w.uhid[0], &event, sizeof event, MSG_DONTWAIT);
    EXPECT_EQ(w.ended(), End::ClientGone);
}
