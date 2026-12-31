#include "otppicture.h"

#include "passwordlogic.h"
#include "recognition.h"
#include "tool.h"

#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QPointer>
#include <QThread>

#include <memory>

namespace passwords {

namespace {
// Preview's own (previewlogic.h), and the formats of a photograph or a picture of the screen: no decoder more than those reads a file here.
constexpr int kMaxSide = 16384;
constexpr int kAllocationMb = 256;
const QList<QByteArray> kFormats{"png", "jpeg", "webp", "bmp", "gif"};

// Which of them it is, asked of their own decoders alone.
QByteArray formatOf(QBuffer &file)
{
    for (const QByteArray &format : kFormats) {
        QImageReader one(&file, format);
        one.setAutoDetectImageFormat(false);
        if (one.canRead())
            return format;
    }
    return {};
}

QImage decoded(QByteArray &file)
{
    QBuffer buffer(&file);
    const QByteArray format = buffer.open(QIODevice::ReadOnly) ? formatOf(buffer) : QByteArray();
    if (format.isEmpty())
        return {};
    QImageReader reader(&buffer, format);
    reader.setAutoDetectImageFormat(false);
    QImageReader::setAllocationLimit(kAllocationMb);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > kMaxSide || size.height() > kMaxSide)
        return {};
    // (a photograph is made smaller while it is read)
    constexpr int side = preview::kRecognitionMaxSide;
    if (!reader.supportsAnimation() && (size.width() > side || size.height() > side))
        reader.setScaledSize(size.scaled(side, side, Qt::KeepAspectRatio));
    return reader.read();
}
} // namespace

QByteArray greyPicture(const QImage &image)
{
    constexpr int side = preview::kRecognitionMaxSide;
    if (image.isNull() || image.width() > kMaxSide || image.height() > kMaxSide)
        return {};
    const QImage small = image.width() > side || image.height() > side ? image.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    // White under what is clear: the colour of a clear point is often black, as the code is.
    QImage flat(small.size(), QImage::Format_RGB32);
    if (flat.isNull())
        return {};
    flat.fill(Qt::white);
    QPainter(&flat).drawImage(0, 0, small);
    QByteArray out;
    QBuffer buffer(&out);
    return buffer.open(QIODevice::WriteOnly) && flat.convertToFormat(QImage::Format_Grayscale8).save(&buffer, "pgm") ? out : QByteArray();
}

QByteArray greyPicture(QByteArray &&file)
{
    QByteArray held = std::move(file);
    const QByteArray out = held.isEmpty() || held.size() > kMaxPicture ? QByteArray() : greyPicture(decoded(held));
    wipe(held);
    return out;
}

QStringList otpTexts(const QByteArray &printed)
{
    QStringList out;
    QString text = QString::fromUtf8(printed);
    for (const QStringView line : QStringView(text).split(QLatin1Char('\n'))) {
        const qsizetype colon = line.indexOf(QLatin1Char(':'));
        const QString one = line.mid(colon + 1).trimmed().toString();
        if (line.startsWith(QLatin1String("QR-Code:")) && one.startsWith(QLatin1String("otpauth"), Qt::CaseInsensitive) && !out.contains(one))
            out.append(one);
    }
    wipe(text);
    return out;
}

void readPicture(QObject *owner, std::function<QByteArray()> picture, PictureRead done, const QString &program)
{
    const preview::Recognition command = preview::recognitionCommand(QStringLiteral("qr"), QString());
    const QString path = program.isEmpty() ? QStringLiteral("/usr/bin/") + command.program : program;
    const auto grey = std::make_shared<QByteArray>();
    // (it ends by itself, whatever happens to the window: it only decodes a picture)
    QThread *decoder = QThread::create([picture = std::move(picture), grey] { *grey = picture(); });
    QObject::connect(decoder, &QThread::finished, decoder, &QObject::deleteLater);
    QObject::connect(decoder, &QThread::finished, owner, [owner, grey, path, command, done = std::move(done)] {
        if (grey->isEmpty()) {
            done(PictureError::Unreadable, {});
            return;
        }
        if (!QFileInfo(path).isExecutable()) {
            wipe(*grey);
            done(PictureError::NoProgram, {});
            return;
        }
        runTool(
            owner, path, command.arguments, preview::kRecognitionTimeoutMs,
            [done](int code, const QByteArray &printed) {
                constexpr int kFound = 0, kNothing = 4; // zbarimg(1), EXIT STATUS
                if (code != kFound && code != kNothing) {
                    done(PictureError::Unreadable, {});
                    return;
                }
                QStringList found = otpTexts(printed);
                done(found.isEmpty() ? PictureError::NoCode : found.size() > 1 ? PictureError::Several : PictureError::None, found.size() == 1 ? found.constFirst() : QString());
                for (QString &one : found)
                    wipe(one);
            },
            *grey);
        wipe(*grey);
    });
    decoder->start(QThread::LowPriority);
}

} // namespace passwords
