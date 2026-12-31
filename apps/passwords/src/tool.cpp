#include "tool.h"

#include "passwordlogic.h"

#include <QProcess>
#include <QTimer>

#include <memory>
#include <sys/resource.h>
#include <utility>

namespace passwords {

void runTool(QObject *owner, const QString &program, const QStringList &arguments, int ms, std::function<void(int, const QByteArray &)> done,
             const std::optional<QByteArray> &input)
{
    auto *process = new QProcess(owner);
    const std::shared_ptr<QByteArray> output(new QByteArray, [secret = input.has_value()](QByteArray *held) {
        if (secret)
            wipe(*held);
        delete held;
    });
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
    if (input) {
        process->setStandardErrorFile(QProcess::nullDevice());
        // As Preview runs them (recognition.h): behind everything else.
        process->setChildProcessModifier([] { ::setpriority(PRIO_PROCESS, 0, 19); });
        QObject::connect(process, &QProcess::started, process, [process, input = *input] {
            process->write(input);
            process->closeWriteChannel();
        });
    } else {
        process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process->setStandardInputFile(QProcess::nullDevice());
    }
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
    // The program is stopped with its owner, and says so while the owner is being taken apart: that is for nobody.
    QObject::connect(owner, &QObject::destroyed, process, [over] { *over = true; });
    // (never from inside the call)
    QMetaObject::invokeMethod(process, [process, program, arguments, mode = input ? QIODevice::ReadWrite : QIODevice::ReadOnly] { process->start(program, arguments, mode); }, Qt::QueuedConnection);
}

} // namespace passwords
