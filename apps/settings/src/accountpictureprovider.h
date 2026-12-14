#pragma once

#include <QQuickImageProvider>
#include <QRegularExpression>

#include "accounts.h"

// image://accountpicture/<login>[?v=<n>]: the picture an account set through AccountsService, for Users (ADR-0077; review of
// the Users pane, HIGH-1). Each account sets its own picture without a password, so for every other account it is hostile
// data: never handed to an Image as a file (Qt would choose the decoder by sniffing it: an EPS without a suffix runs
// Ghostscript through kimageformats), only through accounts.h accountPicture, which reads it without following a link, takes a
// PNG or a JPEG by its first bytes and decodes it with that one decoder. Off the GUI thread (ForceAsynchronousImageLoading).
// A refused picture is a null image: the Image fails and the page shows the initials. `?v=` only makes a changed picture be
// read again.
class AccountPictureProvider : public QQuickImageProvider
{
public:
    AccountPictureProvider()
        : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        const QString login = id.section(QLatin1Char('?'), 0, 0);
        static const QRegularExpression plain(QRegularExpression::anchoredPattern(QStringLiteral("[A-Za-z0-9_][A-Za-z0-9_.-]{0,63}")));
        QImage image;
        if (plain.match(login).hasMatch())
            image = grassfield::settings::accountPicture(QStringLiteral("/var/lib/AccountsService/icons/") + login,
                                                         requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(256, 256));
        if (size)
            *size = image.size();
        return image;
    }
};
