// The Vault through the Secret Service (libsecret, asynchronous: gnome-keyring in a Grassfield session). libsecret keeps no password here: each one is
// asked for by its item's path, handed over, and let go.
#pragma once

#include "vault.h"

#include <memory>

namespace passwords {

class SecretVault : public Vault
{
public:
    SecretVault();
    ~SecretVault() override;

    void list(const QList<Attributes> &searches, std::function<void(Result, const Contents &)> done) override;
    void unlock(Done done) override;
    void secret(const QString &id, std::function<void(Result, QByteArray)> done) override;
    bool plain() const override;
    void add(const QString &label, const Attributes &attributes, const QByteArray &secret, Done done) override;
    void setSecret(const QString &id, const QByteArray &secret, Done done) override;
    void remove(const QString &id, Done done) override;

    struct Private;

private:
    std::shared_ptr<Private> d;
};

} // namespace passwords
