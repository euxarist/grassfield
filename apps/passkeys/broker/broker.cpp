#include "broker.h"

#include "../src/wire.h"

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <linux/input.h>
#include <linux/uhid.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace grassfield::passkeys::broker {

namespace {

bool put(int uhid, const uhid_event &event)
{
    ssize_t size;
    do {
        size = ::write(uhid, &event, sizeof event);
    } while (size < 0 && errno == EINTR);
    return size == ssize_t(sizeof event);
}

bool create(int uhid)
{
    uhid_event event{};
    event.type = UHID_CREATE2;
    uhid_create2_req &device = event.u.create2;
    static constexpr char kName[] = "Grassfield Passkeys";
    std::memcpy(device.name, kName, sizeof kName);
    // Of no vendor, and on the bus of the devices that are no hardware: it passes for nobody's key. The programs that look for a key on
    // USB only (ssh, pam_u2f, both through libfido2) do not see it.
    device.bus = BUS_VIRTUAL;
    device.rd_size = kDescriptor.size();
    std::copy(kDescriptor.begin(), kDescriptor.end(), device.rd_data);
    return put(uhid, event);
}

// Never waits: a client that does not read its reports is gone.
bool tell(int client, const void *data, std::size_t size)
{
    return ::send(client, data, size, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(size);
}

// No descriptor comes in with a packet: the kernel refuses it to whoever sends one, so there is never one here to close. The unit asks the
// same of the socket that listens (AcceptFileDescriptors=no), which holds from before the first packet; a kernel older than 6.16 has neither.
void refuseDescriptors(int client)
{
    const int no = 0;
    (void)::setsockopt(client, SOL_SOCKET, SO_PASSRIGHTS, &no, sizeof no);
}

bool notice(int client, Notice what)
{
    return tell(client, &what, sizeof what);
}

} // namespace

End serve(int client, int uhid, const Watch &watch)
{
    refuseDescriptors(client);
    if (!watch.active())
        return End::NotActive;
    if (!create(uhid))
        return End::DeviceFailed;
    if (!notice(client, Notice::Ready))
        return End::ClientGone;

    for (;;) {
        std::array<pollfd, 3> fds{{{client, POLLIN, 0}, {uhid, POLLIN, 0}, {watch.fd, POLLIN, 0}}};
        if (::poll(fds.data(), fds.size(), -1) < 0) {
            if (errno == EINTR)
                continue;
            return End::DeviceFailed;
        }
        if (fds[2].revents)
            watch.changed();
        // Before anything passes, whatever woke this up.
        if (!watch.active())
            return End::NotActive;

        if (fds[0].revents) {
            std::array<std::uint8_t, kReportSize> report{};
            // The true size, even of a packet longer than a report.
            const ssize_t size = ::recv(client, report.data(), report.size(), MSG_DONTWAIT | MSG_TRUNC);
            if (size == 0 || (size < 0 && errno != EAGAIN && errno != EINTR))
                return End::ClientGone;
            if (size > 0) {
                if (size != ssize_t(kReportSize))
                    return End::ClientBroke;
                uhid_event event{};
                event.type = UHID_INPUT2;
                event.u.input2.size = kReportSize;
                std::copy(report.begin(), report.end(), event.u.input2.data);
                if (!put(uhid, event))
                    return End::DeviceFailed;
            }
        }

        if (fds[1].revents & (POLLERR | POLLNVAL))
            return End::DeviceFailed;
        if (fds[1].revents & POLLIN) {
            uhid_event event{};
            const ssize_t size = ::read(uhid, &event, sizeof event);
            if (size < 0 && (errno == EAGAIN || errno == EINTR))
                continue;
            if (size < ssize_t(sizeof event.type))
                return End::DeviceFailed;
            bool heard = true;
            switch (event.type) {
            case UHID_OUTPUT: {
                // The number of the report comes first: 0, as there is only one. Any other size is no report of this device.
                const uhid_output_req &output = event.u.output;
                if (output.rtype == UHID_OUTPUT_REPORT && output.size == kReportSize + 1 && output.data[0] == 0)
                    heard = tell(client, output.data + 1, kReportSize);
                break;
            }
            case UHID_OPEN:
                heard = notice(client, Notice::Opened);
                break;
            case UHID_CLOSE:
                heard = notice(client, Notice::Closed);
                break;
            case UHID_GET_REPORT: {
                // There is none to get or to set. The program that asked waits for a "no", which the client has no part in.
                uhid_event no{};
                no.type = UHID_GET_REPORT_REPLY;
                no.u.get_report_reply.id = event.u.get_report.id;
                no.u.get_report_reply.err = EIO;
                if (!put(uhid, no))
                    return End::DeviceFailed;
                break;
            }
            case UHID_SET_REPORT: {
                uhid_event no{};
                no.type = UHID_SET_REPORT_REPLY;
                no.u.set_report_reply.id = event.u.set_report.id;
                no.u.set_report_reply.err = EIO;
                if (!put(uhid, no))
                    return End::DeviceFailed;
                break;
            }
            default:
                break; // UHID_START, UHID_STOP
            }
            if (!heard)
                return End::ClientGone;
        }
    }
}

} // namespace grassfield::passkeys::broker
