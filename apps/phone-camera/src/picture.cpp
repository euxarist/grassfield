#include "picture.h"

#include "bounds.h"

#include <QBuffer>
#include <QImageReader>
#include <QPainter>

#include <sys/time.h>

namespace grassfield::phonecamera {

void ProcessorBound::set(int seconds)
{
    const itimerval time{{0, 0}, {seconds, 0}};
    ::setitimer(ITIMER_PROF, &time, nullptr);
}

QImage readPicture(const QByteArray &jpeg, int side)
{
    // The mark that begins a scan cannot be in the points of another; one that is by chance in what a phone writes beside the picture counts too.
    if (!jpeg.startsWith("\xff\xd8\xff") || jpeg.count("\xff\xda") > limits::kScans)
        return {};
    const ProcessorBound bound(limits::kReadingSeconds);
    QBuffer buffer;
    buffer.setData(jpeg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "jpeg");
    reader.setDecideFormatFromContent(false);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isEmpty() || size.width() > side || size.height() > side)
        return {};
    return reader.read();
}

qsizetype cameraBytes()
{
    return qsizetype(limits::kWidth) * limits::kHeight * 2;
}

QByteArray blackPicture()
{
    QByteArray out(cameraBytes(), Qt::Uninitialized);
    char *to = out.data();
    for (qsizetype i = 0; i < out.size(); i += 2) {
        to[i] = 16;
        to[i + 1] = char(128);
    }
    return out;
}

QByteArray cameraPicture(const QImage &picture)
{
    const QSize whole(limits::kWidth, limits::kHeight);
    QImage frame;
    if (picture.size() == whole) {
        frame = picture.convertToFormat(QImage::Format_RGB32);
    } else {
        frame = QImage(whole, QImage::Format_RGB32);
        frame.fill(Qt::black);
        QRect place(QPoint(), picture.size().scaled(whole, Qt::KeepAspectRatio));
        place.moveCenter(frame.rect().center());
        QPainter painter(&frame);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(place, picture);
    }
    QByteArray out(cameraBytes(), Qt::Uninitialized);
    uchar *to = reinterpret_cast<uchar *>(out.data());
    for (int y = 0; y < whole.height(); ++y) {
        const QRgb *from = reinterpret_cast<const QRgb *>(frame.constScanLine(y));
        // Two points share their colour.
        for (int x = 0; x < whole.width(); x += 2, from += 2, to += 4) {
            const int r0 = qRed(from[0]), g0 = qGreen(from[0]), b0 = qBlue(from[0]), r1 = qRed(from[1]), g1 = qGreen(from[1]), b1 = qBlue(from[1]);
            const int r = r0 + r1, g = g0 + g1, b = b0 + b1;
            to[0] = uchar(((66 * r0 + 129 * g0 + 25 * b0 + 128) >> 8) + 16);
            to[1] = uchar(((-38 * r - 74 * g + 112 * b + 256) >> 9) + 128);
            to[2] = uchar(((66 * r1 + 129 * g1 + 25 * b1 + 128) >> 8) + 16);
            to[3] = uchar(((112 * r - 94 * g - 18 * b + 256) >> 9) + 128);
        }
    }
    return out;
}

} // namespace grassfield::phonecamera
