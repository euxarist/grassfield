// The secrets of the calendar accounts in the Vault (Secret Service through libsecret, ADR-0113): one item per account, the password of a
// CalDAV account or the whole of a subscribed address, which opens the calendar to whoever has it. Nothing here writes one to a file or a log.
#pragma once

#include <QString>

namespace grassfield::agenda::vault {

enum class Found { Yes, No, Locked }; // Locked: also a Vault that does not answer

// `mayAsk`: the Vault may ask the person to unlock it. Never for a refresh nobody asked for.
Found read(const QString &account, bool mayAsk, QString *secret);
bool write(const QString &account, const QString &name, const QString &secret);
// False when it is still there: the Vault stayed locked, or does not answer.
bool remove(const QString &account);

} // namespace grassfield::agenda::vault
