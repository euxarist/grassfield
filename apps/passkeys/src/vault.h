// The passkeys in the Vault, the session's Secret Service (docs/specs/passkeys.md; ADR-0117), under the schema org.grassfield.Passkey.
//
// An item's attributes, which a Secret Service shows even while it is locked, only find it: the site, the credential and the account's number,
// the last two in base64url. The private key and the names are in the secret, on one line: the key (PKCS #8, base64url), a point, then JSON in
// base64url. Before 1.0.0-rc22 it was two lines, the key and the JSON as it is, which a Vault without a password does not give back.
//
// Every call answers later, on this thread's main context. None is ever cancelled: one may hold the Vault's unlock prompt, which a cancel would
// close under the person's hands (bridges/prompter, KioServer). A caller that no longer waits drops the answer. One that waits for a prompt gets
// none when the Secret Service goes (libsecret 0.21.8): watch() says it.
#pragma once

#include "passkey.h"

#include <QByteArray>
#include <QString>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace grassfield::passkeys::vault {

struct Item {
    std::string site;
    Account account;
    SecretBytes key; // only from read()
};

struct Found {
    std::vector<Item> items; // the newest first
    bool answered = false; // the Vault answered
    bool locked = false; // some of what was found stayed closed
};

// Whether there is one, without unlocking anything.
void exists(const std::string &site, const std::optional<Bytes> &credential, const std::optional<Bytes> &user, std::function<void(bool)> done);
// Every passkey, or a site's, without their keys; `mayAsk`: the Vault may ask to be unlocked.
void list(const std::string &site, bool mayAsk, std::function<void(Found)> done);
// One passkey with its key.
void read(const Bytes &credential, std::function<void(std::optional<Item>)> done);
// Kept, in the place of the item of the same site, account and credential when there is one.
void write(const Item &item, std::function<void(bool)> done);
void remove(const Bytes &credential, std::function<void(bool)> done);
// `gone` each time the Secret Service leaves the bus, for as long as this process runs.
void watch(std::function<void()> gone);

// Before the Vault is asked anything: in the keyrings of `folder` that have no password, the passkeys of before 1.0.0-rc22 are put on one line, so that gnome-keyring
// reads these files again, at its next start if it has refused them in this one. Nothing else of a file changes. How many passkeys it was.
int mend(const QString &folder);

// The text of a secret, and back; for the unit tests too. Each makes one copy of the key, the one it gives: whoever holds it wipes it.
QByteArray pack(const Item &item);
std::optional<Item> unpack(const QByteArray &secret, bool withKey);
QByteArray encoded(const Bytes &bytes);
std::optional<Bytes> decoded(const QByteArray &text);

} // namespace grassfield::passkeys::vault
