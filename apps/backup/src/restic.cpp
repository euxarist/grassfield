#include "restic.h"

#include "runmode.h"

#include <QDir>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

#include <csignal>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <unistd.h>

namespace grassfield::backup {

namespace {

constexpr int kGiveUpMs = 3000; // after a server's first refusal: one more try, not a quarter of an hour of them

// The read end of a pipe that already holds `key` (a pipe takes 64 KB: no writer has to wait). -1 when it failed.
int pipeWith(const QString &key)
{
    int ends[2];
    if (::pipe2(ends, O_CLOEXEC) != 0)
        return -1;
    QByteArray bytes = key.toUtf8();
    const bool ok = ::write(ends[1], bytes.constData(), size_t(bytes.size())) == bytes.size();
    bytes.fill('\0');
    ::close(ends[1]);
    if (!ok) {
        ::close(ends[0]);
        return -1;
    }
    return ends[0];
}

// A file in memory that holds `bytes`, read from its start. -1 when it failed.
int fileWith(const QByteArray &bytes)
{
    const int fd = ::memfd_create("patterns", MFD_CLOEXEC);
    for (qsizetype at = 0; fd >= 0 && at < bytes.size();) {
        const ssize_t n = ::write(fd, bytes.constData() + at, size_t(bytes.size() - at));
        if (n <= 0) {
            ::close(fd);
            return -1;
        }
        at += n;
    }
    return fd;
}

QProcessEnvironment environment(const Repository &r)
{
    const QProcessEnvironment session = QProcessEnvironment::systemEnvironment();
    QProcessEnvironment env;
    for (const char *name : {"HOME", "PATH", "USER", "LOGNAME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR", "SSH_AUTH_SOCK", "TMPDIR", "SSL_CERT_FILE",
                             "SSL_CERT_DIR", "http_proxy", "https_proxy", "no_proxy", "HTTP_PROXY", "HTTPS_PROXY", "NO_PROXY"}) {
        if (session.contains(QLatin1String(name)))
            env.insert(QLatin1String(name), session.value(QLatin1String(name)));
    }
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8")); // reasonFor reads the words
    env.insert(QStringLiteral("RESTIC_PROGRESS_FPS"), QStringLiteral("2"));
    if (r.destination.kind == QLatin1String("s3")) {
        env.insert(QStringLiteral("AWS_ACCESS_KEY_ID"), r.secret.accessKey);
        env.insert(QStringLiteral("AWS_SECRET_ACCESS_KEY"), r.secret.secretKey);
        if (!r.destination.region.isEmpty())
            env.insert(QStringLiteral("AWS_DEFAULT_REGION"), r.destination.region);
    }
    return env;
}

} // namespace

QString Restic::program()
{
    const QString test = apps::runmode::devValue("BACKUP_RESTIC");
    return test.isEmpty() ? QStringLiteral("/usr/bin/restic") : test;
}

Restic::Result Restic::run(const Repository &repository, const QStringList &arguments, int limitMs, const Line &line, const Repository *from,
                           const QByteArray &patterns)
{
    Result result;
    if (m_cancelled) {
        result.reason = QStringLiteral("stopped");
        return result;
    }
    const int key = pipeWith(repository.secret.key);
    const int fromKey = from ? pipeWith(from->secret.key) : -1;
    const int names = patterns.isEmpty() ? -1 : fileWith(patterns);
    if (key < 0 || (from && fromKey < 0) || (!patterns.isEmpty() && names < 0)) {
        for (const int fd : {key, fromKey, names}) {
            if (fd >= 0)
                ::close(fd);
        }
        result.reason = QStringLiteral("failed");
        return result;
    }

    QStringList argv{QStringLiteral("-r"), repository.destination.location(repository.where), QStringLiteral("--password-file"), QStringLiteral("/dev/fd/3")};
    if (repository.destination.kind == QLatin1String("sftp"))
        argv << QStringLiteral("-o") << QStringLiteral("sftp.args=-o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=30 -o ForwardAgent=no -o ClearAllForwardings=yes");
    argv << arguments;
    if (from)
        argv << QStringLiteral("--from-repo") << from->destination.location(from->where) << QStringLiteral("--from-password-file") << QStringLiteral("/dev/fd/4");

    QProcess process;
    process.setProcessEnvironment(environment(repository));
    process.setStandardInputFile(QProcess::nullDevice());
    process.setChildProcessModifier([key, fromKey, names] {
        // Above 5 first: one of them may be on another's number.
        const int a = ::fcntl(key, F_DUPFD_CLOEXEC, 10);
        const int b = fromKey >= 0 ? ::fcntl(fromKey, F_DUPFD_CLOEXEC, 10) : -1;
        const int n = names >= 0 ? ::fcntl(names, F_DUPFD_CLOEXEC, 10) : -1;
        ::dup2(a, 3); // dup2 leaves the copy open across exec
        if (b >= 0)
            ::dup2(b, 4);
        if (n >= 0)
            ::dup2(n, 5);
        // A killed grassfield-backup leaves no restic behind: it ends as if interrupted, without a stale lock.
        ::prctl(PR_SET_PDEATHSIG, SIGINT);
    });

    QEventLoop loop;
    QByteArray pending, errors, said;
    bool late = false;
    const auto take = [&](bool atEnd) {
        const QByteArray chunk = process.readAllStandardOutput();
        if (!line) {
            result.out += chunk;
            return;
        }
        pending += chunk;
        qsizetype start = 0;
        for (qsizetype end = pending.indexOf('\n'); end >= 0; end = pending.indexOf('\n', start)) {
            line(pending.mid(start, end - start));
            start = end + 1;
        }
        pending.remove(0, start);
        if (atEnd && !pending.isEmpty())
            line(pending);
    };
    QObject::connect(&process, &QProcess::readyReadStandardOutput, &loop, [&] { take(false); });
    QTimer limit;
    if (limitMs > 0) {
        limit.setSingleShot(true);
        QObject::connect(&limit, &QTimer::timeout, &loop, [&] {
            late = true;
            process.kill();
        });
        limit.start(limitMs);
    }
    const auto takeErrors = [&](bool atEnd) {
        const QByteArray chunk = process.readAllStandardError();
        errors += chunk;
        said += chunk;
        qsizetype start = 0;
        for (qsizetype end = said.indexOf('\n'); end >= 0 || (atEnd && start < said.size()); end = said.indexOf('\n', start)) {
            const QByteArray one = said.mid(start, end < 0 ? -1 : end - start);
            start = end < 0 ? said.size() : end + 1;
            if (!one.contains("\"message_type\":\"error\""))
                continue;
            ++result.errors;
            if (result.items.size() < kMostItems)
                result.items << QJsonDocument::fromJson(one).object().value(QLatin1String("item")).toString();
        }
        said.remove(0, start);
    };
    QObject::connect(&process, &QProcess::readyReadStandardError, &loop, [&] {
        takeErrors(false);
        if (errors.size() > 64 * 1024)
            errors = errors.right(32 * 1024); // the last words say why
        // restic tries a server again for a quarter of an hour. A question with a limit is one that somebody waits for.
        if (limitMs > 0 && limit.remainingTime() > kGiveUpMs) {
            const QString why = reasonFor(1, QString::fromUtf8(errors));
            if (why == QLatin1String("offline") || why == QLatin1String("login"))
                limit.start(kGiveUpMs);
        }
    });
    QObject::connect(&process, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&process, &QProcess::errorOccurred, &loop, [&](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            loop.quit();
    });
    m_process = &process;
    process.start(program(), argv);
    ::close(key);
    if (fromKey >= 0)
        ::close(fromKey);
    if (names >= 0)
        ::close(names);
    if (process.state() != QProcess::NotRunning)
        loop.exec();
    m_process = nullptr;
    take(true);
    takeErrors(true);

    result.code = process.exitStatus() == QProcess::NormalExit && process.error() != QProcess::FailedToStart ? process.exitCode() : -1;
    if (m_cancelled)
        result.reason = QStringLiteral("stopped");
    else if (late)
        result.reason = reasonFor(1, QString::fromUtf8(errors));
    else if (process.error() == QProcess::FailedToStart)
        result.reason = QStringLiteral("program");
    else if (result.code != 0 && result.code != 3) // 3: a backup was made, some files could not be read
        result.reason = reasonFor(result.code, QString::fromUtf8(errors));
    if (late && result.reason == QLatin1String("failed"))
        result.reason = QStringLiteral("offline");
    if (!result.ok() && result.reason != QLatin1String("stopped")) {
        // The journal gets restic's last line (it holds paths and addresses, never a key).
        const QByteArray last = errors.trimmed().split('\n').last().left(400);
        std::fprintf(stderr, "grassfield-backup: restic %s: %s (%d): %s\n", qPrintable(arguments.value(0)), qPrintable(result.reason), result.code, last.constData());
    }
    return result;
}

void Restic::cancel()
{
    m_cancelled = true;
    if (m_process && m_process->processId() > 0)
        ::kill(pid_t(m_process->processId()), SIGINT);
}

} // namespace grassfield::backup
