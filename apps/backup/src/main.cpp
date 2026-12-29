// grassfield-backup (owner decision Q-129, ADR-0104; docs/specs/backup.md): the backups of the home folder. Settings and Files run it with a
// verb and read one JSON object; the units of packaging/systemd run `run --scheduled` every hour and `run-restore`. What a request
// holds that must not be seen in a list of processes (keys, identifiers) comes on the standard input as a JSON object.
#include "engine.h"

#include "translationloader.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QSocketNotifier>

#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

using grassfield::backup::Engine;

namespace {

int g_signalPipe[2] = {-1, -1};

void onSignal(int)
{
    const char byte = 1;
    [[maybe_unused]] const ssize_t n = ::write(g_signalPipe[1], &byte, 1);
}

QJsonObject input()
{
    QFile in;
    return in.open(stdin, QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.read(1024 * 1024)).object() : QJsonObject();
}

int answer(const QJsonObject &o)
{
    const QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    return o.value(QLatin1String("ok")).toBool() ? 0 : 1;
}

} // namespace

int main(int argc, char **argv)
{
    // Keys pass through this process: no core file, and no reading of its memory by the session's other programs.
    // Neither of the programs it starts, which hold them too: Settings and Files run it without a unit.
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    const rlimit none{0, 0};
    ::setrlimit(RLIMIT_CORE, &none);
    qunsetenv("QDBUS_DEBUG");
    ::umask(0077);
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("grassfield-backup"));
    grassfield::i18n::install(grassfield::i18n::systemLanguage());

    Engine engine;
    // Stopped (the unit, the end of the session): restic ends as if interrupted, and what is saved stays valid.
    if (::pipe2(g_signalPipe, O_CLOEXEC | O_NONBLOCK) == 0) {
        auto *notifier = new QSocketNotifier(g_signalPipe[0], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [&engine, notifier] {
            notifier->setEnabled(false);
            engine.cancel();
        });
        struct sigaction action = {};
        action.sa_handler = onSignal;
        for (const int s : {SIGTERM, SIGINT, SIGHUP})
            ::sigaction(s, &action, nullptr);
    }

    const QStringList args = QCoreApplication::arguments().mid(1);
    const QString verb = args.value(0);
    const auto takes = [&](const char *name, int count) { return verb == QLatin1String(name) && args.size() == count + 1; };
    if (takes("state", 0))
        return answer(engine.state());
    if (takes("setup", 0))
        return answer(engine.setup(input()));
    if (takes("remove", 1))
        return answer(engine.remove(args.at(1)));
    if (takes("sheet", 1))
        return answer(engine.sheet(args.at(1)));
    if (takes("set", 0))
        return answer(engine.set(input()));
    if (takes("older", 0))
        return answer(engine.older());
    if (takes("repair", 0))
        return answer(engine.repair());
    if (takes("now", 0))
        return answer(engine.now());
    if (takes("stop", 0))
        return answer(engine.stop());
    if (takes("snapshots", 1))
        return answer(engine.snapshots(args.at(1)));
    if (takes("clouds", 0))
        return answer(engine.clouds());
    if (takes("restore", 0))
        return answer(engine.restore(input()));
    if (takes("versions", 1))
        return answer(engine.versions(args.at(1)));
    if (takes("list", 3))
        return answer(engine.list(args.at(1), args.at(2), args.at(3)));
    if (takes("fetch", 3))
        return answer(engine.fetch(args.at(1), args.at(2), args.at(3)));
    if (takes("put", 0))
        return answer(engine.put(input()));
    if (takes("run", 0) || (takes("run", 1) && args.at(1) == QLatin1String("--scheduled")))
        return engine.run(args.size() == 2);
    if (takes("run-restore", 0))
        return engine.runRestore();
    std::fputs("usage: grassfield-backup state | setup | remove ID | sheet FILE | set | older | repair | now | stop | snapshots ID | clouds | restore\n"
               "       | versions PATH | list ID SNAPSHOT PATH | fetch ID SNAPSHOT PATH | put | run [--scheduled] | run-restore\n"
               "setup, set, restore and put read a JSON object on the standard input\n", stderr);
    return 2;
}
