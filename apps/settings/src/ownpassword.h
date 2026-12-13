#pragma once

#include "systembus.h"

#include <QByteArray>
#include <QDBusObjectPath>
#include <QMetaType>
#include <QString>

#include <memory>

// Settings > Users > your own account > Change Password… (owner decision of 2026-12-13, ADR-0077 section 1b). One's own
// password changes the way passwd(1) changes it: through PAM (/etc/pam.d/passwd), with the current password and no
// administrator. Settings drives the system's /usr/bin/passwd, setuid root and unchanged, on a pseudo-terminal; it writes no
// system file and runs nothing of its own as root. The Vault (gnome-keyring's login keyring) is then given the new password
// through gnome-keyring's own D-Bus interface, because Omarchy's /etc/pam.d/passwd has no pam_gnome_keyring line.
// Security-sensitive (R12).
namespace grassfield::settings {

// The program on the other end of the pseudo-terminal, as an interface the tests replace.
class PasswdPeer
{
public:
    virtual ~PasswdPeer() = default;
    // Starts it; false (and `error`) when it could not be started.
    virtual bool start(QString *error) = 0;
    // What it wrote, waiting at most `timeoutMs` for the first byte; "" with *eof true once it closed its end.
    virtual QByteArray read(int timeoutMs, bool *eof) = 0;
    virtual bool write(const QByteArray &bytes) = 0;
    // Ends it (SIGKILL first when `kill`, or when it has not ended within a moment) and returns its exit status, -1 when it
    // was killed or the status is unknown.
    virtual int finish(bool kill) = 0;
};

// The real one: `program` (always /usr/bin/passwd outside the tests) with no argument at all, so it changes the account of
// the process that runs it; on a new pseudo-terminal whose echo is off; with an environment of LC_ALL=C, LANG=C, PATH and
// TERM only (the prompts in English, nothing of the session's environment); every other descriptor closed. No password is
// ever in its argument vector or its environment: they go through the terminal only.
std::unique_ptr<PasswdPeer> ptyPasswd(const QString &program = QStringLiteral("/usr/bin/passwd"));

struct OwnPasswordResult {
    QString reason; // "" when passwd said the password was updated; else the written reason
    QString detail; // what passwd and PAM said (no password in it), for Show Details
};

// The exchange (C locale): "Current password:" gets `current`, "New password:" and "Retype new password:" get `next`, each
// once. Asked a second time for the current password (it was wrong) or for a new one (PAM refused it: too short, used
// before…), it stops passwd at once and says so: never a second try. Any other prompt stops it too. Each step waits at most
// `stepMs` for passwd, the whole at most `totalMs`. Success is passwd's "password updated successfully" and an exit status
// of 0. The buffers that held a password or passwd's output are wiped before they are freed.
OwnPasswordResult changeOwnPassword(PasswdPeer &peer, const QString &current, const QString &next, int stepMs = 15000, int totalMs = 90000);

// The Vault: gnome-keyring's login keyring (/org/freedesktop/secrets/collection/login) re-keyed from `current` to `next`
// through org.gnome.keyring.InternalUnsupportedGuiltRiddenInterface.ChangeWithMasterPassword on the session bus, in a
// "plain" Secret Service session opened for it and closed after (the secrets go only to gnome-keyring-daemon on the
// person's own session bus). Returns "updated", "none" (no login keyring, or no gnome-keyring) or "kept" (gnome-keyring
// refused: the keyring has a password of its own).
QString rekeyLoginKeyring(BusCaller &sessionBus, const QString &current, const QString &next);

// One Secret Service secret, (oayays): the session, its parameters ("" for plain), the value and its content type.
struct SecretValue {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

} // namespace grassfield::settings

Q_DECLARE_METATYPE(grassfield::settings::SecretValue)
