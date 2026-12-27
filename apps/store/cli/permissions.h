// What a Flatpak can reach, in the words of the Store's pages (docs/specs/grassland.md GL15, GL24; ADR-0049): the same sentences as
// qml/Store.js permissionItem, translated once, under its context. tst_permissions.cpp holds the two to the same list of kinds.
#pragma once

#include "flatpakpermissions.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace grassfield::land {

struct PermissionLine {
    QString group;      // files, network, devices, sound, display, keys, services, background, sandbox, other
    QString text, note; // the note says what a wide grant means; "" when the text says it all
    bool calm = false;  // a note that reassures
};
PermissionLine permissionLine(const store::FlatpakGrant &grant);
QString permissionGroup(const QString &id);

// One line for each group, in the Store's order: "Files and Folders: Downloads (read and write), Music (read only)".
QStringList permissionLines(const QList<store::FlatpakGrant> &grants);
// The notes that warn, each once.
QStringList permissionWarnings(const QList<store::FlatpakGrant> &grants);
// What an update lets an app reach that it could not, one line each; empty when it asks for nothing more.
QStringList newPermissions(const QList<store::FlatpakPermissionChange> &changes);

} // namespace grassfield::land
