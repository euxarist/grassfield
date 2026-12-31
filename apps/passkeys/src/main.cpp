// grassfield-passkeys: the passkeys of the session's browsers, kept in the Vault (docs/specs/passkeys.md; ADR-0117).
//
//   grassfield-passkeys --status | --on | --off     the service, for this person: {"state", "on", "running", "device"}
//   grassfield-passkeys --list                      {"state", "passkeys": [{"id", "site", "account", "name", "created"}]}
//   grassfield-passkeys --forget ID                 one passkey goes from the Vault
//   grassfield-passkeys --rename ID                 its name in our lists, read on the standard input; empty: the site's again
//   grassfield-passkeys --daemon                    the service itself (grassfield-passkeys.service)
//
// Exit: 0 done; 1 failed; 2 usage; 3 refused; 4 no such passkey; 5 the Vault is locked. Neither a key nor a site's number for an account is ever
// written out.
//
// A development run (ADR-0019) works only on private test buses, never reaches the system's broker, and turns nothing on or off, but with stand-ins:
// GRASSFIELD_PASSKEYS_BROKER, GRASSFIELD_PASSKEYS_WINDOW, GRASSFIELD_PASSKEYS_SYSTEMCTL (and GRASSFIELD_PASSKEYS_SYSTEMCTL_MS, how long it is waited for).
#include "control.h"
#include "daemon.h"
#include "runmode.h"
#include "testbus.h"
#include "vault.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QStandardPaths>
#include <QStringList>

#include <cstdio>

#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

namespace {

namespace runmode = grassfield::apps::runmode;
using namespace grassfield::passkeys;

// Whatever DBUS_SYSTEM_BUS_ADDRESS says in a session.
constexpr char kSystemBus[] = "unix:path=/run/dbus/system_bus_socket";
constexpr char kBroker[] = "/run/grassfield-passkeys/broker.sock";
constexpr char kWindow[] = "/usr/lib/grassfield/grassfield-passkeys-window";

int usage()
{
    std::fputs("usage: grassfield-passkeys --status | --on | --off | --list | --forget ID | --rename ID | --daemon\n", stderr);
    return control::Usage;
}

int refuse(const char *why)
{
    std::fprintf(stderr, "grassfield-passkeys: refused: %s\n", why);
    return control::Refused;
}

bool testBus(const char *variable)
{
    return qgetenv("GF_TEST_BUS") == "1" && grassfield::apps::isPrivateTestBus(qEnvironmentVariable(variable), qEnvironmentVariable("GF_TEST_BUS_DIR"));
}

} // namespace

int main(int argc, char **argv)
{
    // Private keys pass through this process, the service or --rename in a terminal: no core file, and no other program of the person may read
    // its memory.
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    const rlimit none{0, 0};
    ::setrlimit(RLIMIT_CORE, &none);
    // These print D-Bus messages with their arguments.
    for (const char *name : {"G_DBUS_DEBUG", "G_MESSAGES_DEBUG", "QDBUS_DEBUG", "SECRET_DEBUG"})
        ::unsetenv(name);

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("grassfield-passkeys"));
    const QStringList args = QCoreApplication::arguments().sliced(1);
    if (::getuid() == 0)
        return refuse("it is a person's program, not root's");
    const bool dev = runmode::dev();
    const QString command = args.value(0);
    const auto isOne = [&](std::initializer_list<const char *> names) {
        return std::any_of(names.begin(), names.end(), [&](const char *name) { return command == QLatin1String(name); });
    };

    if (args.size() == 1 && isOne({"--status", "--on", "--off"}))
        return dev ? control::unit(command, runmode::devValue("PASSKEYS_SYSTEMCTL"), runmode::devValue("PASSKEYS_SYSTEMCTL_MS").toInt() ?: control::kSystemctlMs)
                   : control::unit(command, QStringLiteral("/usr/bin/systemctl"));

    const bool list = args.size() == 1 && command == QLatin1String("--list");
    const bool one = args.size() == 2 && isOne({"--forget", "--rename"});
    const bool daemon = args.size() == 1 && command == QLatin1String("--daemon");
    if (!list && !one && !daemon)
        return usage();
    if (dev && !testBus("DBUS_SESSION_BUS_ADDRESS"))
        return refuse("a dev session runs it only on a private test bus (GF_TEST_BUS=1, GF_TEST_BUS_DIR)");
    if (!daemon)
        return control::passkeys(command, args.value(1));

    if (!dev && !runmode::session())
        return refuse("not a Grassfield session");
    Daemon::Options options{QString::fromLatin1(kBroker), false, QString::fromLatin1(kWindow)};
    QString systemBus = QString::fromLatin1(kSystemBus);
    if (dev) {
        options = {runmode::devValue("PASSKEYS_BROKER"), true, runmode::devValue("PASSKEYS_WINDOW")};
        systemBus = qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS");
        if (options.broker.isEmpty() || options.window.isEmpty() || !testBus("DBUS_SYSTEM_BUS_ADDRESS"))
            return refuse("a dev session needs a test broker, a test window and a private test system bus");
    }
    const QDBusConnection bus = QDBusConnection::connectToBus(systemBus, QStringLiteral("grassfield-passkeys-system"));
    if (!bus.isConnected()) {
        std::fputs("grassfield-passkeys: no system bus\n", stderr);
        return control::Failed; // the unit starts it again
    }
    if (const int mended = vault::mend(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/keyrings")))
        std::fprintf(stderr, "grassfield-passkeys: %d passkeys are in the form of now in the Vault's file; when it does not open, restart the computer once\n", mended);
    Daemon service(options, bus);
    service.start();
    return QCoreApplication::exec();
}
