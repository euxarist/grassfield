#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QUrl>

#include <cstdio>
#include <cstring>
#include <sys/prctl.h>
#include <sys/resource.h>

#include "globalmenu.h"
#include "inputcolors.h"
#include "inputsecrets.h"
#include "keywindow.h"
#include "passwordsapp.h"
#include "passwordsinstance.h"
#include "runmode.h"
#include "secretvault.h"
#include "synconce.h"
#include "testbus.h"
#include "textrender.h"
#include "translationloader.h"
#include "windowchrome.h"

#ifndef GRASSFIELD_PASSWORDS_QML_DIR
#define GRASSFIELD_PASSWORDS_QML_DIR "/usr/share/grassfield/passwords/qml"
#endif
#ifndef GRASSFIELD_VERSION
#define GRASSFIELD_VERSION "unknown" // the real one comes from VERSION (cmake/GrassfieldVersion.cmake, build-direct.sh)
#endif

namespace runmode = grassfield::apps::runmode;

int main(int argc, char *argv[])
{
    // Passwords pass through this process: no message of the bus is written out. (No limit or umask of ours: the browser that Open starts would have them too.)
    for (const char *name : {"QDBUS_DEBUG", "G_DBUS_DEBUG", "G_MESSAGES_DEBUG"})
        qunsetenv(name);
    // libsecret answers on GLib's main loop, which Qt runs unless it is told not to.
    qunsetenv("QT_NO_GLIB");
    // A development run never opens the person's own Vault.
    if (runmode::dev()
        && (qgetenv("GF_TEST_BUS") != "1"
            || !grassfield::apps::isPrivateTestBus(qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"), qEnvironmentVariable("GF_TEST_BUS_DIR")))) {
        std::fputs("grassfield-passwords: refused: a dev session runs it only on a private test bus (GF_TEST_BUS=1, GF_TEST_BUS_DIR)\n", stderr);
        return 2;
    }
    // Without a window, for the units of the session: no portal looks at this process, which is out of reach from the start.
    if (argc == 2 && std::strcmp(argv[1], "--sync") == 0) {
        ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
        const rlimit none{0, 0};
        ::setrlimit(RLIMIT_CORE, &none);
        QCoreApplication app(argc, argv);
        app.setApplicationName(QStringLiteral("grassfield-passwords"));
        passwords::SecretVault vault;
        return passwords::syncOnce(&vault, passwords::Sync::stateFolder(), QDBusConnection::systemBus());
    }
    // The Grassfield controls style when it is installed, the Basic style otherwise (as the other apps, GF-085).
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QStringList roots = qEnvironmentVariable("QML_IMPORT_PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
        roots += qEnvironmentVariable("QML2_IMPORT_PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
        roots << QLibraryInfo::path(QLibraryInfo::QmlImportsPath);
        bool installed = false;
        for (const QString &root : std::as_const(roots))
            installed = installed || QFileInfo::exists(root + QStringLiteral("/Grassfield/qmldir"));
        qputenv("QT_QUICK_CONTROLS_STYLE", installed ? "Grassfield" : "Basic");
        if (installed && qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_FALLBACK_STYLE"))
            qputenv("QT_QUICK_CONTROLS_FALLBACK_STYLE", "Basic");
    }

    QGuiApplication app(argc, argv);
    // Out of reach of the other programs of the account (ptrace, /proc/<pid>/mem), and without a core file. Not before this line: the desktop portal looks at
    // /proc/<pid>/root when a program first calls it, and refuses one it cannot look at; Qt's theme just made that call, and the portal keeps its
    // answer for this connection, which the Open and Save panels need. Nothing was read from the Vault yet.
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    // The app's static text is rasterised natively (ADR-0039 Q5, step 19), as every app.
    grassfield::apps::applyTextRenderType();
    // Before any QML: no global menu item may hold Qt's first shortcut id (globalmenu.h).
    grassfield::apps::reserveFirstShortcutId(app);
    // ADR-0015: the window draws its own chrome (QML property gfChromeRole), tagged for the compositor.
    new grassfield::apps::ChromeTagger(&app);
    grassfield::i18n::installForApplication(); // English source; fr via grassfield_fr.qm
    app.setApplicationName(QStringLiteral("grassfield-passwords"));
    app.setApplicationVersion(QStringLiteral(GRASSFIELD_VERSION));
    app.setOrganizationName(QStringLiteral("Grassfield"));
    app.setDesktopFileName(QStringLiteral("org.grassfield.Passwords")); // Wayland app id: org.grassfield.Passwords.desktop

    QCommandLineParser parser;
    parser.setApplicationDescription(QObject::tr("See and change the passwords kept in the Vault."));
    parser.addHelpOption();
    parser.addVersionOption();
    // (done above, without a window; listed for --help)
    parser.addOption({QStringLiteral("sync"), QObject::tr("Bring the passwords in step with the file shared between your devices, without a window.")});
    parser.process(app);

    // One instance: a second launch brings the running app's window forward with its activation token.
    passwords::PasswordsInstance instance;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && passwords::claimOrHandOver(bus, &instance, qEnvironmentVariable("XDG_ACTIVATION_TOKEN")) == passwords::Launch::Leave)
        return 0;

    // The backend outlives the engine (declared first, destroyed last).
    const QDBusConnection system = QDBusConnection::systemBus();
    passwords::SecretVault vault;
    passwords::PolkitConfirmation confirmation(system);
    passwords::PasswordsApp::Places places;
    if (const QString passkeys = runmode::devValue("PASSWORDS_PASSKEYS"); !passkeys.isEmpty())
        places.passkeys = passkeys;
    places.state = passwords::Sync::stateFolder();
    // A development run leaves the units of the person's session alone.
    places.systemctl = runmode::dev() ? runmode::devValue("PASSWORDS_SYSTEMCTL") : QStringLiteral("/usr/bin/systemctl");
    passwords::PasswordsApp backend(&vault, &confirmation, places);
    backend.followLock(system);

    QQmlApplicationEngine engine;
    // ADR-0039 step 17: the window keeps its key look while a shell menu holds the keyboard (keywindow.h).
    new grassfield::apps::KeyWindow(&engine);
    GrassfieldInput::keepSecrets();
    GrassfieldInput::followColors(&engine);
    // Installed Grassfield.Ui lives in the system QML directory; QML_IMPORT_PATH (the tree's ui/ in a dev session) is added
    // after it in reverse, so that its first entry is searched first (as the other apps).
    engine.addImportPath(QStringLiteral("/usr/lib/qt6/qml"));
    const QStringList devPaths = qEnvironmentVariable("QML_IMPORT_PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
    for (auto it = devPaths.crbegin(); it != devPaths.crend(); ++it)
        engine.addImportPath(*it);

    QString qmlDir = runmode::devValue("PASSWORDS_QML");
    if (qmlDir.isEmpty())
        qmlDir = QStringLiteral(GRASSFIELD_PASSWORDS_QML_DIR);
    engine.setInitialProperties({{QStringLiteral("backend"), QVariant::fromValue(&backend)},
                                 {QStringLiteral("globalMenu"), grassfield::apps::globalMenuAvailable()}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl::fromLocalFile(QDir(qmlDir).absoluteFilePath(QStringLiteral("Main.qml"))));
    if (engine.rootObjects().isEmpty())
        return 1;
    QObject *root = engine.rootObjects().constFirst();
    // The registrar may appear later or restart: the window's menus follow it.
    grassfield::apps::followGlobalMenu(root, "globalMenu");
    QObject::connect(&instance, &passwords::PasswordsInstance::activateRequested, root, [root](const QString &token) {
        // The token for Qt's next activation request, then the window comes forward.
        if (!token.isEmpty())
            qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        QMetaObject::invokeMethod(root, "activate");
    });
    return app.exec();
}
