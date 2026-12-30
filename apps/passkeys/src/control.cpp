#include "control.h"

#include "shown.h"
#include "vault.h"

#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include <cstdio>

namespace grassfield::passkeys::control {

namespace {

const QString kUnit = QStringLiteral("grassfield-passkeys.service");
constexpr int kSystemctlMs = 30 * 1000;

int answer(Exit code, QJsonObject o = {})
{
    static constexpr const char *kStates[] = {"done", "failed", "usage", "refused", "not-found", "locked"};
    o.insert(QStringLiteral("state"), QLatin1String(kStates[code]));
    std::printf("%s\n", QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
    return code;
}

bool run(const QString &program, const QStringList &arguments, QByteArray *output = nullptr)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    p.start(program, arguments, QIODevice::ReadOnly);
    if (!p.waitForFinished(kSystemctlMs) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        p.kill();
        p.waitForFinished(1000);
        return false;
    }
    if (output)
        *output = p.readAllStandardOutput();
    return true;
}

// One answer of the Vault, waited for.
template<typename T, typename Start>
T waited(Start start)
{
    QEventLoop loop;
    std::optional<T> result;
    start([&](T value) {
        result = std::move(value);
        loop.quit();
    });
    if (!result)
        loop.exec();
    return std::move(*result);
}

} // namespace

int unit(const QString &command, const QString &systemctl)
{
    if (command != QLatin1String("--status")) {
        if (systemctl.isEmpty()) {
            std::fprintf(stderr, "grassfield-passkeys: dev guard: %s suppressed in a dev session\n", qPrintable(command));
            return answer(Refused);
        }
        const QString verb = command == QLatin1String("--on") ? QStringLiteral("enable") : QStringLiteral("disable");
        if (!run(systemctl, {QStringLiteral("--user"), verb, QStringLiteral("--now"), QStringLiteral("--quiet"), kUnit}))
            return answer(Failed);
    }
    QByteArray text;
    if (!systemctl.isEmpty())
        run(systemctl, {QStringLiteral("--user"), QStringLiteral("show"), QStringLiteral("--property=UnitFileState,ActiveState,StatusText"), kUnit}, &text);
    const auto is = [lines = text.split('\n')](const char *line) { return lines.contains(line); };
    const bool running = is("ActiveState=active");
    return answer(Done, {{QStringLiteral("on"), is("UnitFileState=enabled")},
                         {QStringLiteral("running"), running},
                         // The browsers see the key: false for a moment at the start, and while another session is on the screen.
                         {QStringLiteral("device"), running && is("StatusText=device")}});
}

int passkeys(const QString &command, const QString &id)
{
    if (command == QLatin1String("--list")) {
        // Never asks to unlock: a list is not worth a password nobody expected.
        const auto found = waited<vault::Found>([](auto done) { vault::list({}, false, done); });
        QJsonArray list;
        for (const vault::Item &item : found.items)
            list.append(QJsonObject{{QStringLiteral("id"), QString::fromLatin1(vault::encoded(item.account.credential))},
                                    {QStringLiteral("site"), shownText(item.site, 253)},
                                    {QStringLiteral("account"), accountLine(item.account)},
                                    {QStringLiteral("name"), shownText(item.account.title)},
                                    {QStringLiteral("created"), qint64(item.account.created)}});
        return answer(!found.answered ? Failed : found.locked ? Locked : Done, {{QStringLiteral("passkeys"), list}});
    }
    const auto credential = vault::decoded(id.toLatin1());
    if (!credential || credential->size() != kCredentialSize)
        return answer(Usage);
    if (command == QLatin1String("--forget")) {
        const bool here = waited<bool>([&](auto done) { vault::exists({}, credential, std::nullopt, done); });
        if (!here)
            return answer(NotFound);
        return answer(waited<bool>([&](auto done) { vault::remove(*credential, done); }) ? Done : Failed);
    }
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return answer(Usage);
    const QString name = shownText(input.read(1024).toStdString());
    auto item = waited<std::optional<vault::Item>>([&](auto done) { vault::read(*credential, done); });
    if (!item)
        return answer(NotFound);
    // Empty: the site's name for the account is shown again.
    item->account.title = name.toStdString();
    return answer(waited<bool>([&](auto done) { vault::write(*item, done); }) ? Done : Failed);
}

} // namespace grassfield::passkeys::control
