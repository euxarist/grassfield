#pragma once

// A device as Grassfield shows it. Everything in it that comes from the device is another machine's text: cleaned and bounded
// here, before it reaches the pane or a notification (R12).

#include "Policy.h"

#include <QJsonArray>
#include <QJsonObject>

namespace gf::connect {

    // The engine's PairState, in its order.
    enum class Pairing {
        None,
        Asked,       // this computer asked
        AskedByPeer, // the device asked
        Paired,
        Confirming,  // Grassfield's own: asked from here and accepted there, everything closed until the person says that the codes match
    };

    struct Device {
        QString      id;
        QString      name;    // shown everywhere: its own, with the end of its identifier when another device has the same (nameAmong)
        QString      ownName; // what it calls itself
        QString      kind = QStringLiteral("other"); // phone, tablet, laptop, desktop, tv, other
        Pairing      pairing = Pairing::None;
        bool         reachable = false;
        QString      code;         // the characters both screens show while pairing
        QString      failure;      // why the last pairing asked from here ended: "", "refused", "timeout"
        int          battery = -1; // percent, -1 unknown
        bool         charging = false;
        qint64       lastSeen = 0; // seconds since the epoch, 0 unknown
        QStringList  supported;    // the engine's plugins that this device can use
        PluginStates plugins;
        QStringList  granted;      // the permissions Grassfield keeps itself (Permission::kept)
        QString      edge;         // where this computer's pointer goes to it: "left", "right", "above", "below", "" not chosen

        bool operator==(const Device&) const = default;
    };

    // One line of at most `max` characters: no control, format (a direction override would reorder the sentence around a name)
    // or private character, blanks joined.
    QString cleanText(const QString& text, qsizetype max);
    // The same for a text of several lines: at most `lines` of them, none empty.
    QString cleanLines(const QString& text, qsizetype max, qsizetype lines);

    // `name`, with the end of the device's identifier when `others`, the identifiers of the devices of the same name, is not empty:
    // "Pixel 9 (3f9a)", as much of it as tells them apart.
    QString nameAmong(const QString& name, const QString& id, const QStringList& others);

    QString kindOf(const QString& engineType);
    // The verification code when it has the form the engine makes ("D8A69204"), else "".
    QString codeOf(const QString& text);

    // `impossible`: the permissions this computer cannot give (SharedInput.h, Folders.h).
    QJsonObject toJson(const Device& device, const QStringList& impossible = {});

} // namespace gf::connect
