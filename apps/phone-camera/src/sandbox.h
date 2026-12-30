#pragma once

// Before the first byte of a phone is read, the program gives up what it does not need (docs/specs/phone-camera.md, "What the program may do"):
// Landlock and a filter of its system calls, for this process and every thread it starts afterwards.

#include <QString>
#include <QStringList>

namespace grassfield::phonecamera {

// From here on: the system's own files can be read, the person's cannot; in `downloads` a new file can be made and written, and none that is
// there read, changed or taken away; `devices` (the camera of the apps) can be written. No program can be started, no socket opened, of the
// network or of another program of this computer, and no other process reached: what the program speaks with, it has already. False when the
// kernel cannot promise it, or when a thread runs already: the caller then stops.
bool confine(const QString &downloads, const QStringList &devices);

} // namespace grassfield::phonecamera
