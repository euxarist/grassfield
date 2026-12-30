// What a synchronisation does, without a Vault and without a disk (docs/specs/passwords.md section "Between devices"; ADR-0120): the logins of the
// Vault and the entries of the file are brought together, and what is to be written in the Vault is given back.
#pragma once

#include "kdbx.h"
#include "passwordlogic.h"

#include <QHash>

#include <optional>

namespace passwords {

// What is known of a login that is on both sides, from the last time they were the same: numbers and dates, never a name or a password.
struct Pair
{
    QString uuid; // the entry of the file
    QString item; // the item of the Vault: a number, which a Vault that is made again gives to another login
    qint64 itemChanged = 0;
    qint64 entryChanged = 0;
    qint64 itemMade = 0; // which tells the item from another one with its number
    qint64 entryPlaced = 0; // a deletion from before is no news
    bool asked = false; // it is gone from one side with many others, and the person has not answered yet
};

// An entry of the file that a browser could fill: a website's address, a password, and nothing that only the program that wrote it understands.
struct FileLogin
{
    QString uuid;
    QString site;
    QString user;
    QString profile;
    qint64 changed = 0;
    kdbx::Node *entry = nullptr;
    qint64 placed = 0;
};
std::optional<FileLogin> loginOf(const QString &uuid, kdbx::Node *entry);

class SyncPlan
{
public:
    // What to do when most of the logins of one side are gone at once.
    enum class Gone { Ask, Delete, Restore };
    static constexpr int kMany = 5;

    // To be done in the Vault, once the file is written when `needsFile`.
    struct Write
    {
        QString uuid;
        QString item; // the one that changes or goes; "" for a new one
        qint64 itemChanged = 0;
        Attributes attributes; // of the one that is added; empty when an item changes or goes
        QByteArray secret;
        bool needsFile = false;
        qint64 entryChanged = 0;
        qint64 entryPlaced = 0;

        bool removes() const { return attributes.isEmpty() && secret.isEmpty(); }
    };

    // `older`: the file is one from before the last that was seen. What it says was deleted may be there again since.
    SyncPlan(kdbx::File &file, const QList<Entry> &items, const QList<Pair> &pairs, qint64 now, Gone gone = Gone::Ask, bool older = false);
    ~SyncPlan();
    SyncPlan(const SyncPlan &) = delete;

    // The items whose passwords the comparison needs, then the comparison itself.
    QStringList needed() const;
    void run(const QHash<QString, QByteArray> &secrets);

    // The results.
    bool fileChanged = false;
    QList<Write> writes;
    // On both sides now, or once the file is written (`waiting`); those of `writes` are added when the Vault has them.
    QList<Pair> settled, waiting;
    int sent = 0; // to the file
    int received = 0; // to the Vault
    int removed = 0; // from one side
    // How many are gone at once from the file, or from the Vault (one is enough there when nothing that was known is left): nothing of these was done,
    // and the person is asked.
    int goneFromFile = 0;
    int goneFromVault = 0;

private:
    struct Meeting
    {
        Entry item;
        FileLogin login;
        bool itemMoved = true; // changed since the last time, or never met
        bool entryMoved = true;
        qint64 known = 0; // the date the entry had then
    };

    void send(const Meeting &meeting, const QByteArray &secret);
    void receive(const Meeting &meeting, const QByteArray &secret, bool both);

    kdbx::File &m_file;
    qint64 m_now;
    QList<Meeting> m_meetings;
    QList<Entry> m_new; // only in the Vault
    QList<FileLogin> m_others; // only in the file
    QList<Entry> m_leaveVault;
    QStringList m_leaveFile;
    QHash<QString, QString> m_items; // key -> the item of the Vault that has it
};

} // namespace passwords
