#pragma once

// The camera that the apps of this computer see (docs/specs/phone-camera.md, "The camera of the apps"): a device of v4l2loopback, which every
// app sees, or a node of PipeWire, which those that ask the camera portal see.

#include <QByteArray>
#include <QList>
#include <QString>

#include <functional>
#include <memory>

namespace grassfield::phonecamera {

class Camera {
public:
    virtual ~Camera() = default;
    // The name in the apps' lists.
    virtual QString name() const = 0;
    // A picture of cameraBytes() (picture.h). False once the camera is gone.
    virtual bool show(const QByteArray &picture) = 0;
};

// The loopback device to use among those of `devices` (/sys/class/video4linux): the one the package names, "Phone Camera", else another one of
// v4l2loopback's, which the person made for something else. {path in /dev, name}; empty for none.
struct Loopback {
    QString path;
    QString name;
};
QList<Loopback> loopbacks(const QString &devices);

// Opened for as long as it lives; null when none of `candidates` takes pictures now (another program writes to it).
std::unique_ptr<Camera> openLoopback(const QList<Loopback> &candidates);

// What makes a camera of PipeWire, on a connection opened now: once the program is confined (sandbox.h) it could not be. Empty when PipeWire does
// not run; it gives null once the connection is gone.
std::function<std::unique_ptr<Camera>()> pipeWire();

// The command that adds the loopback device to a computer whose kernel is of the package `kernel` ("linux-omarchy", "linux"): one line for a
// terminal.
QString setupCommand(const QString &kernel);
// The package of the kernel that runs, "" when it does not say.
QString kernelPackage();

} // namespace grassfield::phonecamera
