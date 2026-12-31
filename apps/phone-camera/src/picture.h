#pragma once

// What a phone sends as a picture, read within bounds (docs/specs/phone-camera.md, "Limits"): JPEG alone, its size and its scans known and
// accepted before it is decoded, and never passed on as it came.

#include <QByteArray>
#include <QImage>

namespace grassfield::phonecamera {

// While it lives the process may use the processor for `seconds`, all its threads together: past them the system ends it (SIGPROF).
class ProcessorBound {
public:
    explicit ProcessorBound(int seconds) { set(seconds); }
    ~ProcessorBound() { set(0); }
    ProcessorBound(const ProcessorBound &) = delete;
    ProcessorBound &operator=(const ProcessorBound &) = delete;

private:
    static void set(int seconds);
};

// The picture in `jpeg`, upright; null when it is not a JPEG, or one with a side longer than `side` or of more than limits::kScans scans, each of
// which goes over the whole picture again.
QImage readPicture(const QByteArray &jpeg, int side);

// The picture whole in the middle of the size the apps get (limits::kWidth by kHeight), black around it, as YUY2 (BT.601, the usual range of a
// camera): two bytes for each point.
QByteArray cameraPicture(const QImage &picture);
QByteArray blackPicture();
qsizetype cameraBytes();

} // namespace grassfield::phonecamera
