// `grassfield-passwords --sync`: one synchronisation without a window, for the units of the session (packaging/systemd/grassfield-passwords-sync.*).
#pragma once

#include "sync.h"

class QDBusConnection;

namespace passwords {

// Runs once and ends, at the limit if it is not done: nothing when it is off, when the session is locked or not on the screen, or when the Vault is closed. It asks nothing, and never
// opens the Vault. 0 whatever came of it: the app says what stands in the way (the state keeps it).
int syncOnce(Vault *vault, const QString &folder, const QDBusConnection &system, int waitMs = 3000, int limitMs = 3 * 60 * 1000);

} // namespace passwords
