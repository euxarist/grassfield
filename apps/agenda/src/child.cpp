#include "child.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QJsonDocument>

#include <csignal>
#include <sys/prctl.h>
#include <unistd.h>

namespace grassfield::agenda::child {

namespace {
constexpr qint64 kMostAnswer = 32 * 1024 * 1024; // bytes
} // namespace

std::unique_ptr<QProcess> start(const QStringList &arguments)
{
    auto child = std::make_unique<QProcess>();
    child->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    child->setStandardInputFile(QProcess::nullDevice());
    child->setChildProcessModifier([parent = ::getpid()] {
        ::prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (::getppid() != parent) // it is gone already
            ::_exit(1);
    });
    child->start(QCoreApplication::applicationFilePath(), arguments, QIODevice::ReadOnly);
    return child->waitForStarted() ? std::move(child) : nullptr;
}

std::optional<QJsonObject> answerOf(QProcess *child, int milliseconds)
{
    const QDeadlineTimer until(milliseconds);
    while (child->state() != QProcess::NotRunning && !until.hasExpired() && child->bytesAvailable() <= kMostAnswer)
        child->waitForReadyRead(int(until.remainingTime()));
    if (child->state() != QProcess::NotRunning) {
        child->kill();
        child->waitForFinished();
        return std::nullopt;
    }
    const QJsonDocument answer = QJsonDocument::fromJson(child->readAllStandardOutput());
    if (child->exitStatus() != QProcess::NormalExit || child->exitCode() != 0 || !answer.isObject())
        return std::nullopt;
    return answer.object();
}

} // namespace grassfield::agenda::child
