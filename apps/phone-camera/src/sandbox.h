#pragma once

// Before the first byte of a phone is read, the program gives up what it does not need (docs/specs/phone-camera.md, "What the program may do"):
// Landlock, for this process and every thread it starts afterwards.

#include <QString>
#include <QStringList>

namespace grassfield::phonecamera {

// From here on: the system's own files can be read, the person's cannot; files can be written in `downloads`, neither read nor taken away;
// `devices` (the camera of the apps) can be written; no program can be started; no TCP connection can be opened to anybody, no other port. False
// when the kernel cannot promise it, or when a thread runs already: the caller then stops.
bool confine(const QString &downloads, const QStringList &devices);

} // namespace grassfield::phonecamera
