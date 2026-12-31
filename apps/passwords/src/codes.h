// The one-time codes of the window (docs/specs/passwords.md section "One-time codes"; ADR-0125): the one that shows and changes by itself, the one that is being
// added, and the key that is shown to take it elsewhere. A key is read from the Vault after the person's confirmation, one at a time, and let go with what it served.
#pragma once

#include "confirmation.h"
#include "otp.h"
#include "otpmigration.h"
#include "otppicture.h"
#include "vault.h"

#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <functional>
#include <memory>

namespace passwords {

class Codes : public QObject
{
    Q_OBJECT
    // The digits of the chosen account's code while they show (kShownMs at most), else "".
    Q_PROPERTY(QString shown READ shown NOTIFY digitsChanged)
    // How many seconds the digits stay the same, and out of how many: of the code that shows, or of the one being added.
    Q_PROPERTY(int left READ left NOTIFY ticked)
    Q_PROPERTY(int period READ period NOTIFY digitsChanged)
    // The one being added, once its key was read: {issuer, account, form}, and its digits while the window has the keyboard. `form` says what is unusual in it.
    Q_PROPERTY(QVariantMap draft READ draft NOTIFY changed)
    Q_PROPERTY(QString draftDigits READ draftDigits NOTIFY digitsChanged)
    // A picture is being read.
    Q_PROPERTY(bool reading READ reading NOTIFY changed)
    // The key of the chosen account's code while it shows (kSetupMs at most): {title, key, form, code: {size, rows} or null}; else empty.
    Q_PROPERTY(QVariantMap setup READ setup NOTIFY changed)
    // How many the Vault has.
    Q_PROPERTY(int count READ count NOTIFY changed)

public:
    static constexpr int kShownMs = 30 * 1000;
    // Long enough to type a key of thirty-two characters on another device.
    static constexpr int kSetupMs = 120 * 1000;

    explicit Codes(Vault *vault, QObject *parent = nullptr);
    ~Codes() override;

    QString shown() const { return m_adding ? QString() : m_digits; }
    int left() const { return m_left; }
    int period() const { return m_otp.period; }
    QVariantMap draft() const;
    QString draftDigits() const { return m_adding ? m_digits : QString(); }
    bool reading() const { return m_reading; }
    QVariantMap setup() const { return m_setup; }
    int count() const { return m_count; }
    void setCount(int count);

    // The code of the chosen account: after the confirmation of a password.
    Q_INVOKABLE void reveal();
    Q_INVOKABLE void conceal();
    Q_INVOKABLE void copy();
    // Its key: after a confirmation of its own, each time.
    Q_INVOKABLE void showSetup();
    Q_INVOKABLE void hideSetup();
    Q_INVOKABLE void copySetup();
    // One to add, for the chosen login or for an account whose password is not here (`alone`). Then its key: typed (what is wrong with it is the answer, "" when
    // nothing is), or in a picture (drafted() or refused() follows). The export code of another app that has several accounts is for several().
    Q_INVOKABLE void begin(bool alone);
    Q_INVOKABLE QString consider(const QString &text);
    Q_INVOKABLE void considerFile(const QUrl &file);
    Q_INVOKABLE void considerClipboard();
    // Another key, or none: what was read is let go.
    Q_INVOKABLE void drop();
    Q_INVOKABLE void copyDraft();
    // Keeps it: added() or failed() follows. The names are those of an account that stands alone.
    Q_INVOKABLE void add(const QString &issuer, const QString &account);

    void setFront(bool front);
    // The session locks.
    void stop();
    static QString said(OtpError error);
    static QString said(PictureError error);

    // Given by the app: the chosen login or account, its code ({} when it has none), the confirmation, a text into the clipboard with what is said of it, and the
    // words for what the Vault refused.
    std::function<Entry()> chosen;
    std::function<Entry()> code;
    // The passwords are being read or written: several accounts have to wait.
    std::function<bool()> busy;
    std::function<void(std::function<void()>, Confirmation::What)> confirmed;
    std::function<void(const QString &, const QString &)> copied;
    std::function<void(Vault::Result)> say;
    // Tests only.
    std::function<qint64()> clock; // milliseconds since 1970
    QString pictureProgram;
    int shownMs = kShownMs;
    int setupMs = kSetupMs;

signals:
    void changed();
    void digitsChanged();
    void ticked();
    void drafted();
    // An export code with more than one account, or with one that cannot be kept: nothing of it is a draft. `file`: the picture that it was in.
    void several(const std::shared_ptr<passwords::Migration> &accounts, const QString &file);
    void refused(const QString &message);
    void failed(const QString &message);
    // It is in the Vault with these attributes; `file`: the picture that it came from, which still holds its key.
    void added(const QMap<QString, QString> &attributes, const QString &file);

private:
    QString consider(const QString &text, const QString &file);
    void run(const Otp &otp, bool adding);
    void tick();
    void read(std::function<QByteArray()> picture, const QString &file);
    void whole(std::function<void(Otp &)> then, Confirmation::What what);

    Vault *m_vault;
    Otp m_otp;
    QString m_digits;
    int m_left = 0;
    bool m_adding = false;
    bool m_front = false;
    bool m_reading = false;
    bool m_writing = false;
    // The login that the new one is of; an empty id: it stands alone.
    Entry m_target;
    QString m_file;
    QVariantMap m_setup;
    int m_count = 0;
    // An answer that was asked for before something else is dropped.
    int m_look = 0;
    int m_picture = 0;
    QTimer m_tick;
    QTimer m_shownTimer;
    QTimer m_setupTimer;
};

} // namespace passwords
