// The QR code of a one-time code, in a picture (docs/specs/passwords.md section "One-time codes"; ADR-0125): decoded here, within Preview's bounds, and handed to
// zbarimg on its standard input, as grey points. Only the decoders of five formats are given the file, no program is, and the app writes none.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>

#include <functional>

class QImage;

namespace passwords {

constexpr qint64 kMaxPicture = 32 * 1024 * 1024;

// The points as zbarimg reads them (a binary PGM); empty when it is no picture, or one past the bounds.
QByteArray greyPicture(const QImage &image);
QByteArray greyPicture(QByteArray &&file);

// The otpauth addresses among what zbarimg says, each once.
QStringList otpTexts(const QByteArray &printed);

enum class PictureError { None, Unreadable, NoCode, Several, NoProgram };
using PictureRead = std::function<void(PictureError, QString)>;

// `picture`, away from the main loop, makes the points. `done` comes once, later, on the main loop, unless `owner` goes.
void readPicture(QObject *owner, std::function<QByteArray()> picture, PictureRead done, const QString &program = QString());

} // namespace passwords
