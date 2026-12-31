#include "code.h"

#include <QProcess>

#include <algorithm>

namespace grassfield::phonecamera {

QStringList codeRows(const QByteArray &printed)
{
    // Versions 1 to 40, four light modules on each side.
    constexpr int kLeast = 29, kMost = 185;
    QStringList out;
    QList<QByteArray> lines = printed.split('\n');
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    if (lines.size() < kLeast || lines.size() > kMost)
        return {};
    for (const QByteArray &line : std::as_const(lines)) {
        if (line.size() != 2 * lines.size())
            return {};
        QString row;
        for (qsizetype i = 0; i < line.size(); i += 2) {
            if (line.at(i) != line.at(i + 1) || (line.at(i) != '#' && line.at(i) != ' '))
                return {};
            row += QLatin1Char(line.at(i) == '#' ? '1' : '0');
        }
        out.append(row);
    }
    return out;
}

QStringList codeOf(const QByteArray &text)
{
    QProcess qrencode;
    qrencode.setProgram(QStringLiteral("/usr/bin/qrencode"));
    qrencode.setArguments({QStringLiteral("-t"), QStringLiteral("ASCII"), QStringLiteral("-m"), QStringLiteral("4"), QStringLiteral("-l"), QStringLiteral("L"), QStringLiteral("-o"),
                           QStringLiteral("-")});
    qrencode.setStandardErrorFile(QProcess::nullDevice());
    qrencode.start();
    if (!qrencode.waitForStarted(3000))
        return {};
    qrencode.write(text);
    qrencode.closeWriteChannel();
    if (!qrencode.waitForFinished(3000)) {
        qrencode.kill();
        qrencode.waitForFinished(1000);
        return {};
    }
    return qrencode.exitCode() == 0 ? codeRows(qrencode.readAllStandardOutput()) : QStringList();
}

} // namespace grassfield::phonecamera
