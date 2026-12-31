#include "devices.h"

#include "tool.h"
#include "vaulttext.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFileInfo>

namespace passwords {

namespace {

constexpr double kStrongBits = 75;
constexpr int kUnitMs = 30 * 1000;
constexpr int kLogindMs = 5000;
constexpr int kMaxShown = 300;

} // namespace

Devices::Devices(Vault *vault, const QString &folder, const QString &systemctl, QObject *parent)
    : QObject(parent)
    , m_vault(vault)
    , m_systemctl(systemctl)
    , m_sync(vault, folder)
{
    connect(&m_sync, &Sync::changed, this, &Devices::changed);
    connect(&m_sync, &Sync::finished, this, [this](const Sync::Report &report) {
        if (report.busy)
            m_soon.start(laterMs); // (the one that systemd started has its turn)
        if (report.received + report.removed > 0)
            emit brought();
        emit changed();
    });
    m_soon.setSingleShot(true);
    connect(&m_soon, &QTimer::timeout, this, [this] { m_sync.run(); });
    m_shownTimer.setSingleShot(true);
    connect(&m_shownTimer, &QTimer::timeout, this, &Devices::conceal);
}

QString Devices::file() const
{
    return QFileInfo(m_sync.file()).fileName().left(kMaxShown);
}

QString Devices::folder() const
{
    if (!on())
        return {};
    const QString path = QFileInfo(m_sync.file()).path(), home = QDir::homePath();
    return (path == home || path.startsWith(home + QLatin1Char('/')) ? QLatin1Char('~') + path.mid(home.size()) : path).left(kMaxShown);
}

QString Devices::last() const
{
    return m_sync.last() > 0 && momentText ? momentText(m_sync.last()) : QString();
}

QString Devices::goneFrom() const
{
    return m_sync.problem() == Sync::Problem::GoneFromFile ? QStringLiteral("file") : m_sync.problem() == Sync::Problem::GoneFromVault ? QStringLiteral("vault") : QString();
}

QString Devices::trouble() const
{
    if (m_sync.problem() == Sync::Problem::Password)
        return tr("The file has another password now: it was changed on another device, or another file took its place.");
    return goneFrom().isEmpty() ? said(m_sync.problem()) : QString();
}

QString Devices::said(Sync::Problem problem)
{
    using P = Sync::Problem;
    switch (problem) {
    case P::None:
    case P::GoneFromFile:
    case P::GoneFromVault:
        break;
    case P::NoFile:
        return tr("The file is not where it was. Its folder may not be there yet; nothing was deleted here.");
    case P::Unreadable:
        return tr("The file cannot be read.");
    case P::NotKdbx:
        return tr("This is not a KeePass file.");
    case P::Older:
        return tr("This file has an older form of KeePass. Save it as KDBX 4 in the app that made it.");
    case P::Unsupported:
        return tr("This file is encrypted in a way that Grassfield cannot read. In the app that made it, choose AES or ChaCha20, with Argon2.");
    case P::TooHeavy:
        return tr("Opening this file would take more memory or time than Grassfield allows. In the app that made it, lower the settings of its key.");
    case P::TooBig:
        return tr("This file is too large.");
    case P::Damaged:
        return tr("The file is damaged, or not whole yet. Nothing was changed in it.");
    case P::Password:
        return tr("This is not the password of the file. A file that also asks for a key file cannot be used here.");
    case P::CannotWrite:
        return tr("The file cannot be written. What changed here goes to it as soon as it can.");
    case P::NoSpace:
        return tr("There is no room left on the disk. The file is as it was.");
    case P::ReadOnly:
        return tr("Something in this file is not known to Grassfield, which only reads it: new passwords come from it, and nothing is written to it.");
    case P::Changing:
        return tr("Another program keeps writing the file. Grassfield tries again later.");
    case P::Exists:
        return tr("There is already a file with this name. Use it, or choose another name.");
    case P::VaultLocked:
        return tr("The Vault is locked.");
    case P::Vault:
        return tr("The Vault could not do that.");
    case P::Copy:
        return tr("Beside the file is a copy that another device left, which could not be brought in: it has another password, takes longer to open than the file, or is damaged.");
    case P::Behind:
        return tr("An older version of the file keeps coming back, so what you delete on another device may stay here. Look at the program that carries the file.");
    case P::Slow:
        return tr("Opening the file took too long. Its folder may be on a server that does not answer, or the settings of its key are too high.");
    }
    return {};
}

QString Devices::strength(const QString &password) const
{
    const double bits = guessBits(password, {}, {});
    return password.isEmpty() ? QString() : bits < kEasyBits ? QStringLiteral("easy") : bits < kStrongBits ? QStringLiteral("good") : QStringLiteral("strong");
}

// On and off -------------------------------------------------------------------------------------

void Devices::create(const QUrl &file, const QString &password)
{
    // (whoever finds the file can try passwords for as long as they like)
    if (strength(password) == QLatin1String("easy")) {
        emit refused(tr("This password is easy to guess, and the file goes to other places: choose a longer one."));
        return;
    }
    begin(file, password, true);
}

void Devices::join(const QUrl &file, const QString &password)
{
    begin(file, password, false);
}

void Devices::begin(const QUrl &file, const QString &password, bool isNew)
{
    if (m_busy || !file.isLocalFile() || password.isEmpty() || !keepable(password, kMaxPassword))
        return;
    QString path = QDir::cleanPath(file.toLocalFile());
    if (isNew && !path.endsWith(QLatin1String(".kdbx"), Qt::CaseInsensitive))
        path += QStringLiteral(".kdbx");
    const auto secret = std::shared_ptr<QByteArray>(new QByteArray(password.toUtf8()), [](QByteArray *held) {
        wipe(*held);
        delete held;
    });
    confirmed(
        [this, path, secret, isNew] {
            if (m_busy)
                return;
            m_busy = true;
            emit changed();
            // (the file of another device is used as it is: its password is not this window's to refuse)
            const bool easy = !isNew && strength(QString::fromUtf8(*secret)) == QLatin1String("easy");
            const auto done = [this, easy](Sync::Problem problem) {
                m_busy = false;
                m_easy = problem == Sync::Problem::None ? easy : m_easy;
                emit changed();
                if (problem != Sync::Problem::None) {
                    emit refused(said(problem));
                    return;
                }
                units(true);
                emit turnedOn();
            };
            if (isNew)
                m_sync.create(path, *secret, done);
            else
                m_sync.join(path, *secret, done);
        },
        Confirmation::What::Devices);
}

void Devices::leave()
{
    if (m_busy || !on())
        return;
    confirmed(
        [this] {
            m_busy = true;
            m_soon.stop();
            emit changed();
            m_sync.turnOff([this](Sync::Problem problem) {
                m_busy = false;
                emit changed();
                if (problem != Sync::Problem::None) {
                    emit failed(said(problem));
                    return;
                }
                units(false);
                emit turnedOff();
            });
        },
        Confirmation::What::Devices);
}

// A login that the browser saves goes to the file without the window: a timer, and a look at the keyring's folder. Off, nothing runs.
void Devices::units(bool on)
{
    if (m_systemctl.isEmpty())
        return;
    runTool(this, m_systemctl,
            {QStringLiteral("--user"), on ? QStringLiteral("enable") : QStringLiteral("disable"), QStringLiteral("--now"), QStringLiteral("--quiet"), QStringLiteral("grassfield-passwords-sync.timer"),
             QStringLiteral("grassfield-passwords-sync.path")},
            kUnitMs, [this, on](int code, const QByteArray &) {
                if (code != 0 && on)
                    emit failed(tr("The session could not be told to do this by itself: the file is only looked at while this window is open."));
            });
}

// The file's password ------------------------------------------------------------------------------

void Devices::password(std::function<void(const QString &)> then)
{
    if (!on())
        return;
    confirmed(
        [this, then = std::move(then), look = ++m_look] {
            m_vault->list({filePasswordAttributes()}, [this, then, look](Vault::Result result, const Vault::Contents &contents) {
                if (result != Vault::Result::Ok || contents.items.isEmpty()) {
                    emit failed(contents.locked ? said(Sync::Problem::VaultLocked) : said(Sync::Problem::Vault));
                    return;
                }
                m_vault->secret(contents.items.constFirst().id, [this, then, look](Vault::Result result, QByteArray secret) {
                    if (result != Vault::Result::Ok) {
                        emit failed(said(result == Vault::Result::Locked ? Sync::Problem::VaultLocked : Sync::Problem::Vault));
                    } else if (look == m_look) {
                        QByteArray kept = grassfield::apps::fromVault(secret);
                        QString text = QString::fromUtf8(kept);
                        then(text);
                        wipe(text);
                        wipe(kept);
                    }
                    wipe(secret);
                });
            });
        },
        // (it opens all of them, wherever the file is: no yes that was kept serves for it)
        Confirmation::What::Devices);
}

void Devices::reveal()
{
    password([this](const QString &text) {
        m_shown = QString(text.constData(), text.size());
        m_shownTimer.start(shownMs);
        emit changed();
    });
}

void Devices::copy()
{
    password([this](const QString &text) { copied(text); });
}

void Devices::conceal()
{
    ++m_look;
    m_shownTimer.stop();
    if (m_shown.isEmpty())
        return;
    wipe(m_shown);
    emit changed();
}

// The runs -----------------------------------------------------------------------------------------

void Devices::now()
{
    if (!m_busy)
        m_sync.run();
}

void Devices::answer(bool remove)
{
    if (!goneFrom().isEmpty())
        m_sync.run(remove ? SyncPlan::Gone::Delete : SyncPlan::Gone::Restore);
}

void Devices::schedule()
{
    if (on() && !m_busy)
        m_soon.start(soonMs);
}

void Devices::stop()
{
    m_soon.stop();
    conceal();
    m_sync.stop();
}

void sessionOpen(const QDBusConnection &system, QObject *owner, std::function<void(bool)> done)
{
    // (a call without a bus never answers)
    if (!system.isConnected()) {
        QMetaObject::invokeMethod(owner, [done = std::move(done)] { done(false); }, Qt::QueuedConnection);
        return;
    }
    // "auto": the session of this process, or the one its user has on the screen (a unit of the user is in none).
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1/session/auto"), QStringLiteral("org.freedesktop.DBus.Properties"),
                                                       QStringLiteral("GetAll"));
    call << QStringLiteral("org.freedesktop.login1.Session");
    auto *watcher = new QDBusPendingCallWatcher(system.asyncCall(call, kLogindMs), owner);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, owner, [done = std::move(done)](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        const QVariantMap properties = reply.isValid() ? reply.value() : QVariantMap();
        const QVariant locked = properties.value(QStringLiteral("LockedHint"));
        done(properties.value(QStringLiteral("Active")).toBool() && locked.typeId() == QMetaType::Bool && !locked.toBool());
    });
}

} // namespace passwords
