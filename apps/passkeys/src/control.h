// What the Passwords app and Settings run (docs/specs/passkeys.md, "The commands"): one command, one line of JSON on the standard output.
#pragma once

#include <QString>
#include <QStringList>

namespace grassfield::passkeys::control {

// The exit status.
enum Exit { Done = 0, Failed = 1, Usage = 2, Refused = 3, NotFound = 4, Locked = 5 };

// Each call of systemctl is waited for this long.
inline constexpr int kSystemctlMs = 30 * 1000;

// --status | --on | --off, with `systemctl` ("" in a development run without a stand-in: nothing is on, and nothing is changed).
int unit(const QString &command, const QString &systemctl, int waitMs = kSystemctlMs);
// --list | --forget ID | --rename ID (the new name on the standard input).
int passkeys(const QString &command, const QString &id);

} // namespace grassfield::passkeys::control
