// One switch written in grassfield.json by the Store's rules (ADR-0037 SD20, its Preferences.js): every other key kept, in its order
// and as it was written; a file that is not a JSON object of version 1 is never written over; a missing one starts at version 1. Pure.
#pragma once

#include <QByteArray>
#include <QStringList>

#include <optional>

namespace grassfield::land {

// The whole new file; nullopt when `text` may not be written over. `path`: {"store", "sources", "flathub"}.
std::optional<QByteArray> withSwitch(const QByteArray &text, const QStringList &path, bool value);

} // namespace grassfield::land
