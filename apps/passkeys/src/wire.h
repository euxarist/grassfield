// What the broker says of its device to the one program it serves, a packet of one byte each (docs/specs/passkeys.md; ADR-0117).
#pragma once

#include <cstdint>

namespace grassfield::passkeys {

enum class Notice : std::uint8_t {
    Ready = 1, // the device is there
    Opened = 2, // a program has it open
    Closed = 3, // none has any more
};

} // namespace grassfield::passkeys
