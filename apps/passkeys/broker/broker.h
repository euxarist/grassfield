// The broker of the passkey device (docs/specs/passkeys.md; ADR-0117): a system service that holds /dev/uhid so that no program of a person's has
// to. Whoever can write there can invent a keyboard; whoever talks to the broker can only be a security key.
//
// - One HID device, whose name, numbers and descriptor are written here and nowhere else.
// - Reports of exactly 64 bytes, both ways, between that device and one client. Everything else the kernel says is answered here, and
//   everything else the client says ends the link.
// - Only for the person whose session is on the screen, asked again before every report.
//
// One process for one client, and one client at a time for each person (grassfield-passkeys-broker.socket: Accept=yes, MaxConnectionsPerSource=1). It ends
// with its client; the kernel removes the device when /dev/uhid is closed.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace grassfield::passkeys::broker {

inline constexpr std::size_t kReportSize = 64;

// One collection of the FIDO usage page (0xF1D0): 64 bytes in, 64 bytes out, no numbered report, no feature report. Nothing in it is a
// key, a button or a pointer. The kernel, udev (fido_id) and the browsers know a security key by it.
inline constexpr std::array<std::uint8_t, 34> kDescriptor{
    0x06, 0xd0, 0xf1, // usage page: FIDO alliance
    0x09, 0x01, // usage: authenticator
    0xa1, 0x01, // collection: application
    0x09, 0x20, //   usage: data in
    0x15, 0x00, 0x26, 0xff, 0x00, //   from 0 to 255
    0x75, 0x08, 0x95, 0x40, //   8 bits, 64 times
    0x81, 0x02, //   input: data, variable, absolute
    0x09, 0x21, //   usage: data out
    0x15, 0x00, 0x26, 0xff, 0x00, //
    0x75, 0x08, 0x95, 0x40, //
    0x91, 0x02, //   output: data, variable, absolute
    0xc0, // end
};

enum class End { ClientGone, ClientBroke, NotActive, DeviceFailed };

struct Watch {
    // A descriptor that becomes readable when the sessions change, -1 for none; `changed` empties it.
    int fd = -1;
    std::function<void()> changed;
    // The client's person is the one on the screen, now.
    std::function<bool()> active;
};

// Makes the device and serves until something ends it. `client`: a connected SOCK_SEQPACKET socket. `uhid`: /dev/uhid, open for both.
End serve(int client, int uhid, const Watch &watch);

} // namespace grassfield::passkeys::broker
