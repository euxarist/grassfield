#include "tool.h"

#include <QProcess>
#include <QTimer>

#include <memory>
#include <utility>

namespace passwords {

void runTool(QObject *owner, const QString &program, const QStringList &arguments, int ms, std::function<void(int, const QByteArray &)> done)
{
    auto *process = new QProcess(owner);
    const auto output = std::make_shared<QByteArray>();
    const auto over = std::make_shared<bool>(false);
    const auto end = [process, output, over, done = std::move(done)](int code) {
        // Its end is not heard twice, killed or not.
        if (std::exchange(*over, true))
            return;
        process->disconnect();
        QObject::connect(process, &QProcess::finished, process, &QObject::deleteLater);
        if (process->state() == QProcess::NotRunning)
            process->deleteLater();
        else
            process->kill();
        done(code, code < 0 ? QByteArray() : *output);
    };
    process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process->setStandardInputFile(QProcess::nullDevice());
    QObject::connect(process, &QProcess::readyReadStandardOutput, process, [process, output, end] {
        *output += process->read(kMaxAnswer + 1 - output->size());
        if (output->size() > kMaxAnswer)
            end(-1);
    });
    QObject::connect(process, &QProcess::errorOccurred, process, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(-1);
    });
    QObject::connect(process, &QProcess::finished, process, [process, output, end](int code, QProcess::ExitStatus status) {
        *output += process->read(kMaxAnswer + 1 - output->size());
        end(status == QProcess::NormalExit && output->size() <= kMaxAnswer ? code : -1);
    });
    QTimer::singleShot(ms, process, [end] { end(-1); });
    // (never from inside the call)
    QMetaObject::invokeMethod(process, [process, program, arguments] { process->start(program, arguments, QIODevice::ReadOnly); }, Qt::QueuedConnection);
}

} // namespace passwords
