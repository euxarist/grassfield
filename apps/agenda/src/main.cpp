// grassfield-agenda (ADR-0113; docs/specs/agenda.md): the events of the calendar accounts the person added in Settings › Agenda, read only.
// The shell and Settings run it with a verb and read one JSON object; it ends when that is done, and nothing runs while there is no
// account. What must not be seen in a list of processes (a password, a subscribed address) comes on the standard input.
#include "agenda.h"

#include <QCoreApplication>
#include <QDate>
#include <QFile>
#include <QJsonDocument>

#include <cstdio>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>

using namespace grassfield;

namespace {

QJsonObject input()
{
    QFile in;
    return in.open(stdin, QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.read(64 * 1024)).object() : QJsonObject();
}

int answer(const QJsonObject &o)
{
    const QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    return o.value(QLatin1String("ok")).toBool(true) ? 0 : 1;
}

void bound(int resource, rlim_t most)
{
    const rlimit limit{most, most};
    ::setrlimit(__rlimit_resource(resource), &limit);
}

} // namespace

int main(int argc, char **argv)
{
    // Passwords and secret addresses pass through this process: no core file, and no reading of its memory by the session's other programs.
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    bound(RLIMIT_CORE, 0);
    // What it reads comes from elsewhere: whatever that is, one run ends.
    bound(RLIMIT_CPU, 60);
    // Qt's own messages about a request may hold its address.
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    ::umask(0077);
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("grassfield-agenda"));

    const QStringList args = QCoreApplication::arguments().mid(1);
    const QString verb = args.value(0);
    if (verb == QLatin1String("accounts") && args.size() == 1)
        return answer(agenda::accounts());
    if (verb == QLatin1String("add") && args.size() == 1)
        return answer(agenda::add(input()));
    if (verb == QLatin1String("remove") && args.size() == 2)
        return answer(agenda::remove(args.at(1)));
    if (verb == QLatin1String("show") && args.size() == 4 && (args.at(3) == QLatin1String("on") || args.at(3) == QLatin1String("off")))
        return answer(agenda::show(args.at(1), args.at(2), args.at(3) == QLatin1String("on")));
    if (verb == QLatin1String("refresh")) {
        const bool asked = args.value(1) == QLatin1String("--asked");
        if (args.size() <= (asked ? 3 : 2))
            return answer(agenda::refresh(args.value(asked ? 2 : 1), asked));
    }
    if (verb == QLatin1String("events") && args.size() == 5 && args.at(1) == QLatin1String("--from") && args.at(3) == QLatin1String("--days")) {
        const QDate from = QDate::fromString(args.at(2), Qt::ISODate);
        const int days = args.at(4).toInt();
        if (from.isValid() && days >= 1 && days <= 62)
            return answer(agenda::events(from, days));
    }
    std::fputs("usage: grassfield-agenda accounts | add | remove ID | show ACCOUNT CALENDAR on|off | refresh [--asked] [ID]\n"
               "       | events --from YYYY-MM-DD --days N\n"
               "add reads a JSON object on the standard input\n", stderr);
    return 2;
}
