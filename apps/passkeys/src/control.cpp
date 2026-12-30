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
const QString kOn = QStringLiteral("on");
const QString kRunning = QStringLiteral("running");

int answer(Exit code, QJsonObject o = {})
{
    static constexpr const char *kStates[] = {"done", "failed", "usage", "refused", "not-found", "locked"};
    o.insert(QStringLiteral("state"), QLatin1String(kStates[code]));
    std::printf("%s\n", QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
    return code;
}

// What a call of systemctl wrote, once it did what it was told; nothing when it failed or took too long. What was asked may still be done then.
std::optional<QByteArray> run(const QString &systemctl, const QStringList &arguments, int waitMs)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    p.start(systemctl, QStringList{QStringLiteral("--user")} + arguments, QIODevice::ReadOnly);
    if (!p.waitForFinished(waitMs) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        p.kill();
        p.waitForFinished(1000);
        return std::nullopt;
    }
    return p.readAllStandardOutput();
}

// What systemd says of the unit. Nothing when it says nothing: neither on nor off is claimed then.
std::optional<QJsonObject> state(const QString &systemctl, int waitMs)
{
    std::optional<QByteArray> text = QByteArray();
    if (!systemctl.isEmpty())
        text = run(systemctl, {QStringLiteral("show"), QStringLiteral("--property=UnitFileState,ActiveState,StatusText"), kUnit}, waitMs);
    if (!text)
        return std::nullopt;
    const auto is = [lines = text->split('\n')](const char *line) { return lines.contains(line); };
    const bool running = is("ActiveState=active");
    return QJsonObject{{kOn, is("UnitFileState=enabled")},
                       {kRunning, running},
                       // The browsers see the key: false for a moment at the start, and while another session is on the screen.
                       {QStringLiteral("device"), running && is("StatusText=device")}};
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

int unit(const QString &command, const QString &systemctl, int waitMs)
{
    if (command != QLatin1String("--status") && systemctl.isEmpty()) {
        std::fprintf(stderr, "grassfield-passkeys: dev guard: %s suppressed in a dev session\n", qPrintable(command));
        return answer(Refused);
    }
    // What is said is what systemd shows afterwards, never what a step answered: after enable and disable it reads all its units again, which can
    // outlast the wait on a slow computer, and the change is made all the same. So starting and stopping are steps of their own.
    const QString quiet = QStringLiteral("--quiet");
    if (command == QLatin1String("--on")) {
        run(systemctl, {QStringLiteral("enable"), quiet, kUnit}, waitMs);
        const auto enabled = state(systemctl, waitMs);
        if (enabled && !enabled->value(kOn).toBool())
            return answer(Failed, *enabled);
        const bool started = run(systemctl, {QStringLiteral("start"), quiet, kUnit}, waitMs).has_value();
        const auto now = state(systemctl, waitMs);
        // Started, and nothing runs: outside the Grassfield session the unit has nothing to do.
        return answer(now && now->value(kOn).toBool() && (started || now->value(kRunning).toBool()) ? Done : Failed, now.value_or(QJsonObject()));
    }
    if (command == QLatin1String("--off")) {
        run(systemctl, {QStringLiteral("disable"), quiet, kUnit}, waitMs);
        run(systemctl, {QStringLiteral("stop"), quiet, kUnit}, waitMs);
        const auto now = state(systemctl, waitMs);
        return answer(now && !now->value(kOn).toBool() && !now->value(kRunning).toBool() ? Done : Failed, now.value_or(QJsonObject()));
    }
    const auto now = state(systemctl, waitMs);
    return answer(now ? Done : Failed, now.value_or(QJsonObject()));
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
