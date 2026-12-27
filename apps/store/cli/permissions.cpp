#include "permissions.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>

namespace grassfield::land {

// The context is qml/Store.js's: its sentences and these are one entry of the translations.

namespace {

const QStringList &groups()
{
    static const QStringList ids{QStringLiteral("files"), QStringLiteral("network"), QStringLiteral("devices"), QStringLiteral("sound"), QStringLiteral("display"),
                                 QStringLiteral("keys"), QStringLiteral("services"), QStringLiteral("background"), QStringLiteral("sandbox"), QStringLiteral("other")};
    return ids;
}

QString busName(const QString &name)
{
    const auto is = [&name](const char *one) { return name == QLatin1String(one); };
    if (is("org.freedesktop.secrets"))
        return QCoreApplication::translate("Store", "Your saved passwords");
    if (is("ca.desrt.dconf"))
        return QCoreApplication::translate("Store", "Desktop settings");
    if (is("org.gtk.vfs.*"))
        return QCoreApplication::translate("Store", "Network locations and the Trash");
    if (is("org.freedesktop.NetworkManager"))
        return QCoreApplication::translate("Store", "Network settings");
    if (is("org.freedesktop.GeoClue2"))
        return QCoreApplication::translate("Store", "Your location");
    if (is("org.bluez"))
        return QCoreApplication::translate("Store", "Bluetooth");
    if (is("org.freedesktop.login1"))
        return QCoreApplication::translate("Store", "Sessions, sleep and shutdown");
    if (is("org.freedesktop.UPower"))
        return QCoreApplication::translate("Store", "Battery");
    if (is("org.freedesktop.UDisks2"))
        return QCoreApplication::translate("Store", "Disks");
    if (is("org.freedesktop.Avahi"))
        return QCoreApplication::translate("Store", "Devices on your local network");
    return {};
}

QString userFolder(const QString &word)
{
    const auto is = [&word](const char *one) { return word == QLatin1String(one); };
    if (is("xdg-desktop"))
        return QCoreApplication::translate("Store", "Desktop");
    if (is("xdg-documents"))
        return QCoreApplication::translate("Store", "Documents");
    if (is("xdg-download"))
        return QCoreApplication::translate("Store", "Downloads");
    if (is("xdg-music"))
        return QCoreApplication::translate("Store", "Music");
    if (is("xdg-pictures"))
        return QCoreApplication::translate("Store", "Pictures");
    if (is("xdg-public-share"))
        return QCoreApplication::translate("Store", "Public");
    if (is("xdg-templates"))
        return QCoreApplication::translate("Store", "Templates");
    if (is("xdg-videos"))
        return QCoreApplication::translate("Store", "Videos");
    return {};
}

QString placeText(const QString &place)
{
    const auto is = [&place](const char *one) { return place == QLatin1String(one); };
    if (is("/") || is("host-root"))
        return QCoreApplication::translate("Store", "All files on this computer");
    if (is("host-os"))
        return QCoreApplication::translate("Store", "The system’s programs and libraries");
    if (is("host-etc"))
        return QCoreApplication::translate("Store", "The system’s settings");
    if (is("~"))
        return QCoreApplication::translate("Store", "Your home folder");
    if (is("*"))
        return QCoreApplication::translate("Store", "A folder its path climbs out of (“..”), which could be anywhere");
    const QString head = place.section(QLatin1Char('/'), 0, 0), rest = place.section(QLatin1Char('/'), 1);
    if (const QString folder = userFolder(head); !folder.isEmpty())
        return rest.isEmpty() ? folder : folder + QLatin1Char('/') + rest;
    if (head == QLatin1String("$RUN"))
        return rest.isEmpty() ? QCoreApplication::translate("Store", "Your session’s runtime folder") : QCoreApplication::translate("Store", "Your session’s runtime folder: %1").arg(rest);
    static const QRegularExpression removable(QStringLiteral("^/(run/media|media|mnt)(/|$)"));
    if (removable.match(place).hasMatch())
        return QCoreApplication::translate("Store", "Removable drives");
    return place;
}

} // namespace

QString permissionGroup(const QString &id)
{
    switch (groups().indexOf(id)) {
    case 0:
        return QCoreApplication::translate("Store", "Files and Folders");
    case 1:
        return QCoreApplication::translate("Store", "Network");
    case 2:
        return QCoreApplication::translate("Store", "Camera and Other Devices");
    case 3:
        return QCoreApplication::translate("Store", "Microphone and Speakers");
    case 4:
        return QCoreApplication::translate("Store", "Display");
    case 5:
        return QCoreApplication::translate("Store", "Keys and Passwords");
    case 6:
        return QCoreApplication::translate("Store", "Other Apps and Services");
    case 7:
        return QCoreApplication::translate("Store", "Background and Login");
    case 8:
        return QCoreApplication::translate("Store", "Outside Its Sandbox");
    default:
        return QCoreApplication::translate("Store", "Other");
    }
}

PermissionLine permissionLine(const store::FlatpakGrant &g)
{
    const bool write = g.level >= 2;
    const auto is = [&g](const char *one) { return g.key == QLatin1String(one); };
    const auto mode = [&g, write](const QString &text) {
        return (g.level >= 3 ? QCoreApplication::translate("Store", "%1 (read and write, created if missing)")
                : write      ? QCoreApplication::translate("Store", "%1 (read and write)")
                             : QCoreApplication::translate("Store", "%1 (read only)")).arg(text);
    };
    const auto line = [](const char *group, const QString &text, const QString &note = QString()) { return PermissionLine{QString::fromLatin1(group), text, note, false}; };
    if (is("network"))
        return line("network", QCoreApplication::translate("Store", "The internet and your local network"));
    if (is("allFiles") || is("home") || is("folders")) {
        QString note;
        if (is("allFiles") && (g.name == QLatin1String("/") || g.name == QLatin1String("host-root")))
            note = write ? QCoreApplication::translate("Store", "It can read and change any file you can, including other apps’ data and connected drives.")
                         : QCoreApplication::translate("Store", "It can read any file you can, including other apps’ data and connected drives.");
        else if (is("home"))
            note = write ? QCoreApplication::translate("Store", "It can read and change everything in your home folder, including other apps’ data and settings.")
                         : QCoreApplication::translate("Store", "It can read everything in your home folder, including other apps’ data and settings.");
        return line("files", mode(placeText(g.name)), note);
    }
    if (is("devices"))
        return line("devices", QCoreApplication::translate("Store", "All devices"),
                    QCoreApplication::translate("Store", "Cameras, microphones, game controllers, USB drives and any other device, without asking."));
    if (is("input"))
        return line("devices", QCoreApplication::translate("Store", "Game controllers and other input devices"));
    if (is("usb"))
        return line("devices", QCoreApplication::translate("Store", "USB devices, directly"), QCoreApplication::translate("Store", "Any USB device, without asking."));
    if (is("usbPortal"))
        return line("devices", g.name == QLatin1String("all") ? QCoreApplication::translate("Store", "USB devices, through the USB portal")
                                                              : QCoreApplication::translate("Store", "The USB device %1, through the USB portal").arg(g.name));
    if (is("usbHidden"))
        return line("devices", g.name == QLatin1String("all") ? QCoreApplication::translate("Store", "Hidden from it: every USB device")
                                                              : QCoreApplication::translate("Store", "Hidden from it: the USB device %1").arg(g.name));
    if (is("kvm"))
        return line("devices", QCoreApplication::translate("Store", "Virtual machines, through KVM"));
    if (is("bluetooth"))
        return line("devices", QCoreApplication::translate("Store", "Bluetooth devices, directly"));
    if (is("canbus"))
        return line("devices", QCoreApplication::translate("Store", "CAN bus devices"));
    if (is("printers"))
        return line("devices", QCoreApplication::translate("Store", "Your printers, directly"));
    if (is("smartCards"))
        return line("keys", QCoreApplication::translate("Store", "Smart cards"));
    if (is("audio"))
        return line("sound", QCoreApplication::translate("Store", "Your speakers and microphone"), QCoreApplication::translate("Store", "It can record from the microphone without asking."));
    if (is("x11"))
        return line("display", QCoreApplication::translate("Store", "The X11 display"),
                    QCoreApplication::translate("Store", "Through X11 it can see what other X11 apps show and what you type in them."));
    if (is("x11Fallback"))
        return {QStringLiteral("display"), QCoreApplication::translate("Store", "The X11 display, only where Wayland is missing"),
                QCoreApplication::translate("Store", "This session has Wayland: here it gets no X11."), true};
    if (is("ssh"))
        return line("keys", QCoreApplication::translate("Store", "Your SSH keys, through the SSH agent"));
    if (is("gpg"))
        return line("keys", QCoreApplication::translate("Store", "Your GnuPG keys, through the GnuPG agent"));
    if (is("bus"))
        return line("services", QCoreApplication::translate("Store", "Every service of your session"),
                    QCoreApplication::translate("Store", "Including services that can start programs outside its sandbox."));
    if (is("systemBus"))
        return line("services", QCoreApplication::translate("Store", "Every service of the system"),
                    QCoreApplication::translate("Store", "Including services that change the system’s settings."));
    if (is("sessionService") || is("systemService")) {
        const bool wildcard = g.name.endsWith(QLatin1String(".*"));
        const QString known = busName(g.name);
        const QString shown = !known.isEmpty() ? QCoreApplication::translate("Store", "%1 (%2)").arg(known, g.name) : wildcard ? g.name.chopped(2) : g.name;
        const QString text = (wildcard && known.isEmpty()
                                  ? (write ? QCoreApplication::translate("Store", "Owns every name under “%1”") : QCoreApplication::translate("Store", "Talks to every service under “%1”"))
                                  : (write ? QCoreApplication::translate("Store", "Owns the name “%1”") : QCoreApplication::translate("Store", "Talks to “%1”"))).arg(shown);
        return line(g.name == QLatin1String("org.freedesktop.secrets") ? "keys" : "services",
                    is("systemService") ? QCoreApplication::translate("Store", "%1, on the system").arg(text) : text,
                    wildcard ? QCoreApplication::translate("Store", "A wildcard: services it does not name are included.") : QString());
    }
    if (is("login"))
        return line("background", QCoreApplication::translate("Store", "Programs that start when you log in"),
                    QCoreApplication::translate("Store", "It can add programs that start at your next login, outside its sandbox."));
    if (is("outside"))
        return line("sandbox", QCoreApplication::translate("Store", "Programs outside its sandbox"), QCoreApplication::translate("Store", "Anything it starts this way has all of your access."));
    if (is("devel"))
        return line("sandbox", QCoreApplication::translate("Store", "Developer features that can trace programs"));
    if (is("ipc"))
        return line("other", QCoreApplication::translate("Store", "Memory your other programs share (IPC)"));
    if (is("shm"))
        return line("other", QCoreApplication::translate("Store", "The shared memory folder of your other programs (/dev/shm)"));
    if (is("multiarch"))
        return line("other", QCoreApplication::translate("Store", "32-bit programs"));
    if (is("more"))
        return line("other", g.name == QLatin1String("1") ? QCoreApplication::translate("Store", "1 more permission")
                                                          : QCoreApplication::translate("Store", "%n more permissions", "", g.name.toInt()));
    return line("other", QCoreApplication::translate("Store", "A permission the Store can’t describe: %1").arg(g.key == QLatin1String("other") ? g.name : g.key));
}

QStringList permissionLines(const QList<store::FlatpakGrant> &grants)
{
    QHash<QString, QStringList> byGroup;
    for (const store::FlatpakGrant &g : grants) {
        const PermissionLine l = permissionLine(g);
        byGroup[l.group].append(l.text);
    }
    QStringList out;
    for (const QString &id : groups()) {
        if (byGroup.contains(id))
            out.append(QCoreApplication::translate("Store", "%1: %2").arg(permissionGroup(id), byGroup.value(id).join(QStringLiteral(", "))));
    }
    return out;
}

QStringList permissionWarnings(const QList<store::FlatpakGrant> &grants)
{
    QStringList out;
    for (const store::FlatpakGrant &g : grants) {
        const PermissionLine l = permissionLine(g);
        if (!l.note.isEmpty() && !l.calm && !out.contains(l.note))
            out.append(l.note);
    }
    return out;
}

QStringList newPermissions(const QList<store::FlatpakPermissionChange> &changes)
{
    QStringList out;
    for (const store::FlatpakPermissionChange &c : changes) {
        if (c.kind != store::FlatpakChangeKind::Added && c.kind != store::FlatpakChangeKind::Widened)
            continue;
        const PermissionLine l = permissionLine(c.grant);
        out.append(QCoreApplication::translate("Store", "%1: %2").arg(permissionGroup(l.group), l.text));
    }
    return out;
}

} // namespace grassfield::land
