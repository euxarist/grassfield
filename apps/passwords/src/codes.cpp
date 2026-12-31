#include "codes.h"

#include "../../phone-camera/src/code.h"

#include <QClipboard>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>

#include <memory>
#include <utility>

namespace passwords {

namespace {
// What the window says of a key that is not of the usual form: another app may have to be told.
QString formOf(const Otp &otp)
{
    if (otp.digits == 6 && otp.period == 30 && otp.algorithm == QCryptographicHash::Sha1)
        return {};
    const QString name = otp.algorithm == QCryptographicHash::Sha1 ? QStringLiteral("SHA-1") : otp.algorithm == QCryptographicHash::Sha256 ? QStringLiteral("SHA-256") : QStringLiteral("SHA-512");
    //: What makes a one-time code: its length, how often it changes and the name of a calculation.
    return Codes::tr("%1 digits, every %2 seconds, %3").arg(otp.digits).arg(otp.period).arg(name);
}
} // namespace

Codes::Codes(Vault *vault, QObject *parent)
    : QObject(parent)
    , clock(&QDateTime::currentMSecsSinceEpoch)
    , m_vault(vault)
{
    m_tick.setSingleShot(true);
    connect(&m_tick, &QTimer::timeout, this, &Codes::tick);
    m_shownTimer.setSingleShot(true);
    connect(&m_shownTimer, &QTimer::timeout, this, &Codes::conceal);
    m_setupTimer.setSingleShot(true);
    connect(&m_setupTimer, &QTimer::timeout, this, &Codes::hideSetup);
}

Codes::~Codes()
{
    wipe(m_otp);
    wipe(m_digits);
}

void Codes::setCount(int count)
{
    if (count == m_count)
        return;
    m_count = count;
    emit changed();
}

// The digits, as long as they are wanted -----------------------------------------------------------

void Codes::run(const Otp &otp, bool adding)
{
    m_otp = otp;
    m_adding = adding;
    m_digits.clear();
    tick();
}

void Codes::tick()
{
    if (m_otp.key.isEmpty() || !m_front)
        return;
    const qint64 now = clock();
    m_left = otpLeft(m_otp, now / 1000);
    if (const QString digits = otpCode(m_otp, now / 1000); digits != m_digits) {
        m_digits = digits;
        emit digitsChanged();
    }
    emit ticked();
    m_tick.start(int(1000 - now % 1000));
}

void Codes::conceal()
{
    ++m_look;
    m_shownTimer.stop();
    if (m_adding || m_otp.key.isEmpty())
        return;
    m_tick.stop();
    wipe(m_otp);
    wipe(m_digits);
    emit digitsChanged();
}

void Codes::setFront(bool front)
{
    m_front = front;
    if (front) {
        tick();
        return;
    }
    conceal();
    hideSetup();
    // The key of the one being added stays with its sheet; its digits come back with the keyboard.
    m_tick.stop();
    if (!m_digits.isEmpty()) {
        wipe(m_digits);
        emit digitsChanged();
    }
}

void Codes::stop()
{
    conceal();
    hideSetup();
    drop();
    m_target = Entry();
}

// The chosen account's -------------------------------------------------------------------------------

void Codes::whole(std::function<void(Otp &)> then, Confirmation::What what)
{
    const QString id = code().id;
    if (id.isEmpty())
        return;
    confirmed(
        [this, id, then = std::move(then)] {
            const int look = ++m_look;
            m_vault->secret(id, [this, id, look, then](Vault::Result result, QByteArray secret) {
                QString text = QString::fromUtf8(secret);
                wipe(secret);
                Otp otp;
                if (result != Vault::Result::Ok)
                    say(result);
                else if (look != m_look || id != code().id || !m_front)
                    ; // of use only where it was asked for, and before the person
                else if (readOtp(text, &otp) != OtpError::None)
                    emit failed(tr("The key of this code cannot be read. If the site still knows you, set it up there again."));
                else
                    then(otp);
                wipe(otp);
                wipe(text);
            });
        },
        what);
}

void Codes::reveal()
{
    whole(
        [this](Otp &otp) {
            if (m_adding)
                return;
            run(otp, false);
            m_shownTimer.start(shownMs);
        },
        Confirmation::What::Passwords);
}

void Codes::copy()
{
    whole([this](Otp &otp) { copied(otpCode(otp, clock() / 1000), tr("Code copied. It leaves the clipboard in one minute.")); }, Confirmation::What::Passwords);
}

void Codes::showSetup()
{
    whole(
        [this](Otp &otp) {
            // The names of today: a login may have another user name than when the key was given.
            const Entry of = code();
            if (!of.site.isEmpty())
                otp.account = of.user;
            if (otp.issuer.isEmpty())
                otp.issuer = of.site.isEmpty() ? of.issuer : QUrl(of.site).host();
            QString text = otpAddress(otp);
            QByteArray address = text.toUtf8();
            const QStringList rows = grassfield::phonecamera::codeOf(address);
            wipe(address);
            wipe(text);
            m_setup = {{QStringLiteral("title"), otp.issuer.isEmpty() ? otp.account : otp.issuer},
                       {QStringLiteral("key"), otpKeyText(otp)},
                       {QStringLiteral("form"), formOf(otp)},
                       {QStringLiteral("code"), rows.isEmpty() ? QVariant() : QVariantMap{{QStringLiteral("size"), int(rows.size())}, {QStringLiteral("rows"), rows}}}};
            m_setupTimer.start(setupMs);
            emit changed();
        },
        Confirmation::What::SetupKey);
}

void Codes::hideSetup()
{
    m_setupTimer.stop();
    if (m_setup.isEmpty())
        return;
    m_setup.clear();
    emit changed();
}

void Codes::copySetup()
{
    if (!m_setup.isEmpty() && m_front)
        copied(m_setup.value(QStringLiteral("key")).toString().remove(QLatin1Char(' ')), tr("Key copied. It leaves the clipboard in one minute."));
}

// One to add -----------------------------------------------------------------------------------------

void Codes::begin(bool alone)
{
    conceal();
    drop();
    m_target = alone ? Entry() : chosen();
}

QVariantMap Codes::draft() const
{
    if (!m_adding)
        return {};
    return {{QStringLiteral("issuer"), m_otp.issuer}, {QStringLiteral("account"), m_otp.account}, {QStringLiteral("form"), formOf(m_otp)}};
}

QString Codes::consider(const QString &text)
{
    return consider(text, QString());
}

QString Codes::consider(const QString &text, const QString &file)
{
    if (isMigration(text)) {
        const std::shared_ptr<Migration> from(new Migration(readMigration(text)), [](Migration *held) {
            wipe(held->found.logins);
            delete held;
        });
        if (!from->found.error.isEmpty())
            return tr("This export code could not be read. Show it again in the other app, and take a picture where the whole code is.");
        // One account alone is as any other code: compared first, and for the login that was chosen.
        if (from->found.logins.size() == 1 && from->found.skipped.isEmpty() && from->parts == 1)
            return consider(from->found.logins.constFirst().code, file);
        if (busy())
            return tr("The app is still busy with your passwords. Give this code again in a moment.");
        emit several(from, file);
        return {};
    }
    Otp otp;
    const OtpError error = readOtp(text, &otp);
    if (error == OtpError::None) {
        m_file = file;
        run(otp, true);
        wipe(otp);
        emit changed();
    }
    return said(error);
}

void Codes::considerFile(const QUrl &file)
{
    const QString path = file.toLocalFile();
    read(
        [path] {
            // (a pipe or a device would never end)
            QFile picture(path);
            return QFileInfo(path).isFile() && picture.open(QIODevice::ReadOnly) ? greyPicture(picture.read(kMaxPicture + 1)) : QByteArray();
        },
        path);
}

void Codes::considerClipboard()
{
    const QMimeData *held = QGuiApplication::clipboard()->mimeData();
    const QImage image = held && held->hasImage() ? QGuiApplication::clipboard()->image() : QImage();
    if (image.isNull())
        emit refused(tr("There is no picture in the clipboard. Take one of the part of the screen where the code is, then paste it here."));
    else
        read([image] { return greyPicture(image); }, QString());
}

void Codes::read(std::function<QByteArray()> picture, const QString &file)
{
    if (m_reading)
        return;
    m_reading = true;
    emit changed();
    readPicture(
        this, std::move(picture),
        [this, file, at = m_picture](PictureError error, QString text) {
            if (at == m_picture) {
                m_reading = false;
                emit changed();
                const QString why = error == PictureError::None ? consider(text, file) : said(error);
                if (!why.isEmpty())
                    emit refused(why);
                else if (m_adding)
                    emit drafted();
            }
            wipe(text);
        },
        pictureProgram);
}

void Codes::drop()
{
    // (a picture that is still being read is for nobody: what it says is let go)
    ++m_picture;
    m_file.clear();
    if (std::exchange(m_reading, false))
        emit changed();
    if (!m_adding)
        return;
    m_adding = false;
    m_tick.stop();
    wipe(m_otp);
    wipe(m_digits);
    emit digitsChanged();
    emit changed();
}

void Codes::copyDraft()
{
    if (m_adding && m_front)
        copied(otpCode(m_otp, clock() / 1000), tr("Code copied. It leaves the clipboard in one minute."));
}

void Codes::add(const QString &issuer, const QString &account)
{
    if (!m_adding || m_writing)
        return;
    Otp otp = m_otp;
    Attributes attributes;
    if (m_target.id.isEmpty()) {
        otp.issuer = otpName(issuer);
        otp.account = otpName(account);
        attributes = codeAttributes(otp.issuer, otp.account);
        if (otp.issuer.isEmpty() && otp.account.isEmpty()) {
            wipe(otp);
            emit failed(tr("Type the name of the site, so that you find its code again."));
            return;
        }
    } else {
        attributes = codeAttributes(m_target.profile, m_target.site, m_target.user);
    }
    QString text = otpAddress(otp);
    const auto secret = std::make_shared<QByteArray>(text.toUtf8());
    wipe(text);
    wipe(otp);
    if (secret->isEmpty()) {
        emit failed(tr("This code cannot be kept."));
        return;
    }
    m_writing = true;
    const auto finish = [this, secret, attributes, file = m_file](Vault::Result result) {
        m_writing = false;
        wipe(*secret);
        if (result == Vault::Result::Ok) {
            drop();
            emit added(attributes, file);
        } else {
            emit failed(result == Vault::Result::Locked ? tr("The Vault is locked.") : tr("The Vault could not do that."));
        }
    };
    // An item with the same names would be written over, and the key it holds may be the only one: looked for just before.
    m_vault->list({attributes}, [this, secret, attributes, finish](Vault::Result result, const Vault::Contents &contents) {
        if (result != Vault::Result::Ok || contents.locked) {
            finish(contents.locked ? Vault::Result::Locked : result);
        } else if (!contents.items.isEmpty()) {
            m_writing = false;
            wipe(*secret);
            emit failed(tr("There is already a code for this account. Delete it first if the site gave you a new key."));
        } else {
            m_vault->add(codeLabel(attributes), attributes, *secret, finish);
        }
    });
}

// In words -------------------------------------------------------------------------------------------

QString Codes::said(OtpError error)
{
    switch (error) {
    case OtpError::None:
        break;
    case OtpError::Empty:
        return tr("Type the key that the site shows, or choose a picture of its QR code.");
    case OtpError::Key:
        return tr("This is not a key: a key has letters from A to Z and digits from 2 to 7 only.");
    case OtpError::Short:
        return tr("This key is too short. Look whether all of it is there.");
    case OtpError::Long:
        return tr("This is too long to be a key.");
    case OtpError::Counter:
        return tr("This key makes a new code at each use (HOTP). Only the codes that change with time can be kept here.");
    case OtpError::Kind:
        return tr("This address is not the one of a one-time code.");
    case OtpError::Algorithm:
        return tr("This key asks for a calculation that is not known here. SHA-1, SHA-256 and SHA-512 are.");
    case OtpError::Digits:
        return tr("This key asks for codes of another length than six to eight digits.");
    case OtpError::Period:
        return tr("This key asks for codes that change faster or slower than Grassfield can follow.");
    }
    return {};
}

QString Codes::said(PictureError error)
{
    switch (error) {
    case PictureError::None:
        break;
    case PictureError::Unreadable:
        return tr("This picture could not be read. Choose a PNG or JPEG picture.");
    case PictureError::NoCode:
        return tr("There is no QR code of a one-time code in this picture. Take one where the whole code shows.");
    case PictureError::Several:
        return tr("There are several codes in this picture. Take one of a single code.");
    case PictureError::NoProgram:
        return tr("The program that reads QR codes (zbar) is not installed. Type the key instead: the site shows it beside its code.");
    }
    return {};
}

} // namespace passwords
