#pragma once

// What a phone sends as a picture, read within bounds (docs/specs/phone-camera.md, "Limits"): JPEG alone, its size known and accepted before
// it is decoded, and never passed on as it came.

#include <QByteArray>
#include <QImage>

namespace grassfield::phonecamera {

// The picture in `jpeg`, upright; null when it is not a JPEG, or one with a side longer than `side`.
QImage readPicture(const QByteArray &jpeg, int side);

// The picture whole in the middle of the size the apps get (limits::kWidth by kHeight), black around it, as YUY2 (BT.601, the usual range of a
// camera): two bytes for each point.
QByteArray cameraPicture(const QImage &picture);
QByteArray blackPicture();
qsizetype cameraBytes();

} // namespace grassfield::phonecamera
