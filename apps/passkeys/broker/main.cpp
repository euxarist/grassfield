// grassfield-passkeys-broker (grassfield-passkeys-broker@.service): see broker.h. systemd gives it two descriptors, by name: "connection", the client
// it accepted, and "uhid", /dev/uhid (OpenFile=). It opens nothing itself, takes no argument and reads no setting.
#include "broker.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include <sys/socket.h>
#include <systemd/sd-daemon.h>
#include <systemd/sd-login.h>

using namespace grassfield::passkeys::broker;

namespace {

// The screen of this computer. udev gives a device of no seat, as ours is, to the person who is on this one (70-uaccess.rules).
constexpr char kSeat[] = "seat0";

int fail(const char *why)
{
    std::fprintf(stderr, "grassfield-passkeys-broker: %s\n", why);
    return EXIT_FAILURE;
}

// `uid` has the session on the screen, and it is a person's (not the login screen's).
bool isActive(uid_t uid)
{
    char *session = nullptr;
    char *kind = nullptr;
    uid_t active = 0;
    const bool ok = sd_seat_get_active(kSeat, &session, &active) >= 0 && session && active == uid && sd_session_is_active(session) > 0
        && sd_session_get_class(session, &kind) >= 0 && kind && (std::string_view(kind) == "user" || std::string_view(kind) == "user-early");
    std::free(session);
    std::free(kind);
    return ok;
}

} // namespace

int main()
{
    char **names = nullptr;
    const int count = sd_listen_fds_with_names(1, &names);
    int client = -1;
    int uhid = -1;
    for (int i = 0; i < count; ++i) {
        const std::string_view name = names[i];
        if (name == "connection")
            client = SD_LISTEN_FDS_START + i;
        else if (name == "uhid")
            uhid = SD_LISTEN_FDS_START + i;
    }
    if (count != 2 || client < 0 || uhid < 0)
        return fail("it is started by its socket");

    ucred peer{};
    socklen_t size = sizeof peer;
    int type = 0;
    socklen_t typeSize = sizeof type;
    if (::getsockopt(client, SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0 || size != sizeof peer || ::getsockopt(client, SOL_SOCKET, SO_TYPE, &type, &typeSize) != 0
        || type != SOCK_SEQPACKET)
        return fail("the client cannot be known");
    if (peer.uid == 0)
        return fail("it serves people, not root");

    sd_login_monitor *monitor = nullptr;
    if (sd_login_monitor_new("seat", &monitor) < 0)
        return fail("the sessions cannot be followed");
    const Watch watch{sd_login_monitor_get_fd(monitor), [monitor] { sd_login_monitor_flush(monitor); }, [uid = peer.uid] { return isActive(uid); }};
    const End end = serve(client, uhid, watch);
    sd_login_monitor_unref(monitor);
    switch (end) {
    case End::ClientGone:
    case End::NotActive:
        return EXIT_SUCCESS;
    case End::ClientBroke:
        return fail("the client sent something that is no report");
    case End::DeviceFailed:
        break;
    }
    return fail("the device failed");
}
