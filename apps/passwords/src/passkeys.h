// The passkeys of the browsers, as grassfield-passkeys gives them (docs/specs/passkeys.md, "The commands"; docs/specs/passwords.md, "Passkeys"): the list, the
// switch and Remove. The keys themselves never come here: that program prints none.
#pragma once

#include "rowmodel.h"

#include <QObject>
#include <QVariantMap>

namespace passwords {

class Passkeys : public QObject
{
    Q_OBJECT
    // "opening" (nothing was asked yet, or the first answer is awaited), "ready", "locked" (the Vault is) or "failed".
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // Rows as the passwords': {key, kind: "passkey", title: the site, user: the account, first, easy, uses}. `total`: before the search.
    Q_PROPERTY(messages::RowModel *entries READ entries CONSTANT)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY changed)
    // The one chosen: {key, site, account, added}; empty when there is none.
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY changed)
    Q_PROPERTY(QVariantMap entry READ entry NOTIFY changed)
    // The switch. `known`: it was read. `broken`: it is on, and nothing runs behind it. `busy`: it is being changed, or a passkey removed.
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(bool broken READ broken NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)

public:
    static constexpr const char *kProgram = "/usr/bin/grassfield-passkeys";

    explicit Passkeys(const QString &program, QObject *parent = nullptr);

    QString state() const { return m_state; }
    messages::RowModel *entries() { return &m_rows; }
    int total() const { return int(m_keys.size()); }
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    QString current() const { return m_current; }
    void setCurrent(const QString &id);
    QVariantMap entry() const;
    bool on() const { return m_on; }
    bool known() const { return m_known; }
    bool broken() const { return m_on && !m_running; }
    bool busy() const { return m_busy; }

    // The list and the switch, read again.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void turn(bool on);
    // The one chosen goes from the Vault, for good.
    Q_INVOKABLE void forget();

    // How a date is written, by the settings of the session.
    std::function<QString(qint64)> dateText;
    // Tests only.
    int readMs = 20 * 1000;
    int changeMs = 60 * 1000;

signals:
    void changed();
    void failed(const QString &message);
    void told(const QString &message);

private:
    struct Key
    {
        QString id, site, account;
        qint64 created = 0;
    };

    void show();
    void readStatus();
    void readList();
    void takeStatus(const QJsonObject &answer);

    QString m_program;
    QString m_state = QStringLiteral("opening");
    QList<Key> m_keys;
    messages::RowModel m_rows;
    QString m_query;
    QString m_current;
    bool m_on = false;
    bool m_running = false;
    bool m_known = false;
    bool m_busy = false;
    int m_list = 0;
    int m_status = 0;
};

} // namespace passwords
