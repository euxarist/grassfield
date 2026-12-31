#pragma once

// From the phone's pictures to the apps' camera (docs/specs/phone-camera.md, "The camera of the apps"): the last one that came, about
// thirty times a second at most, and black while none comes.

#include "camera.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <functional>

namespace grassfield::phonecamera {

class Show final : public QObject {
public:
    // `opens` gives the camera, or null; `told` hears "live", "paused", "none" (there is no camera to show in).
    Show(std::function<std::unique_ptr<Camera>()> opens, std::function<void(const QString &state, const QString &camera)> told, QObject *parent = nullptr);

    // False while there is no camera to show it in.
    bool take(const QByteArray &jpeg);
    // The camera leaves the apps.
    void stop();

private:
    void draw();
    void put(const QByteArray &picture);
    void tell(const QString &state);

    std::function<std::unique_ptr<Camera>()> m_opens;
    std::function<void(const QString &, const QString &)> m_told;
    std::unique_ptr<Camera> m_camera;
    QString m_state;
    QByteArray m_waiting;
    QByteArray m_black;
    QElapsedTimer m_drawn;
    QElapsedTimer m_read;
    QTimer m_next;
    QTimer m_watch;
};

} // namespace grassfield::phonecamera
