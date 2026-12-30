// grassfield-phone-camera (ADR-0119; docs/specs/phone-camera.md): a phone's browser as the camera of this computer, or its scanner. The shell
// starts it when the person asks, reads one JSON object a line, and ends it by closing its standard input: it never outlives the shell, and nothing
// listens while it does not run. The order of main() is what the security of it rests on: everything that needs the person's files, another
// program or a connection comes first, then the program gives them up (sandbox.h), and only then is a phone listened to.
#include "camera.h"
#include "certificate.h"
#include "code.h"
#include "desk.h"
#include "bounds.h"
#include "network.h"
#include "picture.h"
#include "runmode.h"
#include "sandbox.h"
#include "server.h"
#include "show.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

#include <csignal>
#include <cstdio>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace grassfield;
using namespace grassfield::phonecamera;

namespace {

// The end of Connect's range (packaging/connect/grassfield-connect-helper), which the firewall lets the home's networks reach while Connect is on.
// Its engine takes its own from the beginning.
constexpr quint16 kFirstPort = 1740, kLastPort = 1764;
constexpr qint64 kPageBytes = 256 * 1024;

void say(const QJsonObject &o)
{
    const QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fflush(stdout);
}

int cannot(const char *why)
{
    say({{QStringLiteral("state"), QStringLiteral("ended")}, {QStringLiteral("why"), QLatin1String(why)}});
    return 1;
}

void bound(int resource, rlim_t most)
{
    const rlimit limit{most, most};
    ::setrlimit(__rlimit_resource(resource), &limit);
}

QByteArray pageText()
{
    const QString own = apps::runmode::devValue("PHONE_CAMERA_PAGE");
    QFile file(own.isEmpty() ? QStringLiteral("/usr/share/grassfield/phone-camera/index.html") : own);
    return file.open(QIODevice::ReadOnly) ? file.read(kPageBytes) : QByteArray();
}

// Qt loads what reads a JPEG, and what it needs for it, at the first one: here, not once the program is confined and a phone's is the first.
bool readsPictures()
{
    QImage point(8, 8, QImage::Format_RGB32);
    point.fill(Qt::black);
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    return point.save(&out, "jpeg") && !readPicture(out.data(), 8).isNull();
}

} // namespace

int main(int argc, char **argv)
{
    // What the shell had open is not this program's: its input, its output and its errors are.
    ::close_range(STDERR_FILENO + 1, ~0U, 0);
    // The camera's pictures and the key of the certificate pass through this process: no core file, and no reading of its memory by the
    // session's other programs.
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    bound(RLIMIT_CORE, 0);
#ifndef __SANITIZE_ADDRESS__ // whose own memory is more than that
    bound(RLIMIT_DATA, rlim_t(1024) * 1024 * 1024);
#endif
    bound(RLIMIT_NOFILE, 128);
    // Qt's own messages about a connection may hold its address, which has the code in it.
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    std::signal(SIGPIPE, SIG_IGN);
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("grassfield-phone-camera"));

    const QStringList args = QCoreApplication::arguments().mid(1);
    if (args.size() != 2 || (args.at(0) != QLatin1String("camera") && args.at(0) != QLatin1String("documents"))) {
        std::fputs("usage: grassfield-phone-camera camera|documents NAME\nNAME begins the names of the documents\n", stderr);
        return 2;
    }
    const QByteArray page = pageText();
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (page.isEmpty() || !readsPictures())
        return cannot("broken");
    // Named as the home folder, or above it, it stands for "none", and the program would keep the right to write there.
    const QString folder = QFileInfo(downloads).canonicalFilePath();
    if (folder.isEmpty() || !QFileInfo(folder).isDir() || (QFileInfo(QDir::homePath()).canonicalFilePath() + QLatin1Char('/')).startsWith(folder + QLatin1Char('/')))
        return cannot("downloads");

    // A development process speaks with this computer alone, or with the address a test names (ADR-0019).
    QList<Place> here;
    if (apps::runmode::dev())
        here = {{QHostAddress(apps::runmode::devValue("PHONE_CAMERA_ADDRESS").isEmpty() ? QStringLiteral("127.0.0.1") : apps::runmode::devValue("PHONE_CAMERA_ADDRESS")), false}};
    else
        here = places();
    if (here.isEmpty())
        return cannot("network");
    QStringList names;
    for (const Place &place : std::as_const(here)) {
        names.append(place.address.toString());
    }
    const QString state = apps::runmode::stateDir();
    ::mkdir(QFile::encodeName(state).constData(), 0700);
    const std::optional<Identity> own = identity(state + QStringLiteral("/phone-camera"), names);
    if (!own)
        return cannot("certificate");
    QList<Server::Door> doors;
    for (const Place &place : std::as_const(here))
        doors.append({place.address, *own});

    const QString devices = apps::runmode::devValue("PHONE_CAMERA_DEVICES");
    const QList<Loopback> loops = loopbacks(devices.isEmpty() ? QStringLiteral("/sys/class/video4linux") : devices);
    QStringList paths;
    for (const Loopback &one : loops)
        paths.append(one.path);
    // PipeWire is spoken with only where there is no such device.
    const auto camera = loops.isEmpty() ? pipeWire() : [&loops] { return openLoopback(loops); };

    QElapsedTimer since;
    since.start();
    const auto clock = [&since] { return since.elapsed(); };
    const QByteArray token = randomWord();

    Show *shown = nullptr;
    const auto end = [&shown](const QByteArray &why) {
        shown->stop();
        say({{QStringLiteral("state"), QStringLiteral("ended")}, {QStringLiteral("why"), QString::fromLatin1(why)}});
        QCoreApplication::quit();
    };
    Show show(
        [&camera] { return camera ? camera() : nullptr; },
        [&loops](const QString &what, const QString &name) {
            say({{QStringLiteral("state"), QStringLiteral("camera")}, {QStringLiteral("camera"), what}, {QStringLiteral("name"), name}, {QStringLiteral("everywhere"), !loops.isEmpty()}});
        });
    shown = &show;
    PhoneDesk desk(token, page, args.at(0).toLatin1(), QSysInfo::machineHostName(), Documents(folder, args.at(1)),
                   {[] { say({{QStringLiteral("state"), QStringLiteral("opened")}}); },
                    [](const QString &kind) { say({{QStringLiteral("state"), QStringLiteral("joined")}, {QStringLiteral("phone"), kind}}); },
                    [&show](const QByteArray &jpeg) { return show.take(jpeg); }, [&show] { show.stop(); },
                    [](int pages) { say({{QStringLiteral("state"), QStringLiteral("pages")}, {QStringLiteral("pages"), pages}}); },
                    [](const QStringList &files) { say({{QStringLiteral("state"), QStringLiteral("written")}, {QStringLiteral("files"), QJsonArray::fromStringList(files)}}); },
                    // Its own answer leaves first.
                    [&app, end] { QTimer::singleShot(200, &app, [end] { end("left"); }); }},
                   clock);
    Server server(desk);
    const quint16 port = server.listen(doors, kFirstPort, kLastPort);
    if (port == 0)
        return cannot("port");

    QJsonArray codes;
    for (const Place &place : std::as_const(here)) {
        const QByteArray address = "https://" + place.address.toString().toLatin1() + ':' + QByteArray::number(port) + '/' + token;
        codes.append(QJsonObject{{QStringLiteral("address"), QString::fromLatin1(address)},
                                 {QStringLiteral("wireless"), place.wireless},
                                 {QStringLiteral("rows"), QJsonArray::fromStringList(codeOf(address))}});
    }

    if (!confine(folder, paths))
        return cannot("sandbox");

    say({{QStringLiteral("state"), QStringLiteral("waiting")},
         {QStringLiteral("codes"), codes},
         {QStringLiteral("port"), port},
         {QStringLiteral("fingerprint"), shortFingerprint(own->certificate)},
         {QStringLiteral("camera"), loops.isEmpty() ? QString() : loops.first().name},
         {QStringLiteral("setup"), loops.isEmpty() ? setupCommand(kernelPackage()) : QString()},
         {QStringLiteral("seconds"), limits::kInviteMs / 1000}});

    QTimer watch;
    watch.setInterval(1000);
    QObject::connect(&watch, &QTimer::timeout, &app, [&desk, end] {
        const QByteArray why = desk.over();
        if (!why.isEmpty())
            end(why);
    });
    watch.start();

    // The shell has nothing to say but its end: whatever comes, or nothing any more, is it.
    QSocketNotifier shell(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&shell, &QSocketNotifier::activated, &app, [&shell, end] {
        shell.setEnabled(false);
        end("stopped");
    });
    return QCoreApplication::exec();
}
