// What Grassfield Passwords asks of the Vault (docs/specs/passwords.md; ADR-0114): the real one is SecretVault (secretvault.h), the tests have a fake.
// Every answer comes later, on the main loop, once; none is cancelled, since a call may hold the prompt that unlocks the Vault (ADR-0035, decision 9-50).
#pragma once

#include "passwordlogic.h"

#include <functional>

namespace passwords {

class Vault
{
public:
    enum class Result { Ok, Absent, Locked, Failed };
    struct Contents
    {
        bool locked = false; // the Vault, or an item found in it
        QList<Item> items;
    };
    using Done = std::function<void(Result)>;

    virtual ~Vault() = default;
    // The items that have the attributes of one of these, without their passwords. Never asks to unlock.
    virtual void list(const QList<Attributes> &searches, std::function<void(Result, const Contents &)> done) = 0;
    // Asks for the Vault's password when it is locked (the session's own sheet does); Locked when the person said no.
    virtual void unlock(Done done) = 0;
    virtual void secret(const QString &id, std::function<void(Result, QByteArray)> done) = 0;
    // An item with the same attributes takes the new password (the Secret Service's rule).
    virtual void add(const QString &label, const Attributes &attributes, const QByteArray &secret, Done done) = 0;
    // The password alone: the attributes and the label stay.
    virtual void setSecret(const QString &id, const QByteArray &secret, Done done) = 0;
    virtual void remove(const QString &id, Done done) = 0;
};

} // namespace passwords
