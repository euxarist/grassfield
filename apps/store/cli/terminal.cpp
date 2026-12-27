#include "terminal.h"

#include "catalog.h"
#include "words.h"

#include <QLocale>

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <langinfo.h>
#include <optional>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace grassfield::land {

namespace {

constexpr int kNoTerminal = 80;  // running text in a pipe
constexpr int kReadable = 100;   // and in a very wide window

int cellsOf(char32_t c)
{
    const int w = ::wcwidth(wchar_t(c));
    return w < 0 ? 0 : w;
}

void write(FILE *to, const QString &text)
{
    const QByteArray bytes = text.toLocal8Bit();
    fwrite(bytes.constData(), 1, size_t(bytes.size()), to);
}

} // namespace

QString clean(const QString &text, int limit)
{
    return store::cleanPlainText(text, limit, false);
}

int cells(const QString &text)
{
    int n = 0;
    const auto points = text.toUcs4();
    for (const char32_t c : points)
        n += cellsOf(c);
    return n;
}

QString fitted(const QString &text, int width)
{
    if (width <= 0 || cells(text) <= width)
        return text;
    QString out;
    int n = 0;
    const auto points = text.toUcs4();
    for (const char32_t c : points) {
        if (n + cellsOf(c) > width - 1)
            break;
        out += QString::fromUcs4(&c, 1);
        n += cellsOf(c);
    }
    while (out.endsWith(QLatin1Char(' ')))
        out.chop(1);
    return out + QChar(0x2026);
}

QString padded(const QString &text, int width, bool right)
{
    const QString fill(qMax(0, width - cells(text)), QLatin1Char(' '));
    return right ? fill + text : text + fill;
}

QStringList wrapped(const QString &text, int width, int indent)
{
    QStringList out;
    const QString margin(indent, QLatin1Char(' '));
    QString row;
    QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    // The command a text ends with ("To install it: grassland install …") stays on one line, to be read and copied whole.
    if (const qsizetype at = words.lastIndexOf(QLatin1String("grassland")); at > 0 && words.at(at - 1).endsWith(QLatin1Char(':'))) {
        const QString command = words.mid(at).join(QLatin1Char(' '));
        if (!command.contains(QLatin1String(". ")) && cells(command) + indent <= width)
            words = words.mid(0, at) << command;
    }
    for (const QString &word : std::as_const(words)) {
        if (!row.trimmed().isEmpty() && width > 0 && cells(row) + 1 + cells(word) > width) {
            out.append(row);
            row = margin + word;
        } else {
            row += (row.trimmed().isEmpty() ? QString() : QStringLiteral(" ")) + word;
        }
    }
    if (!row.trimmed().isEmpty() || out.isEmpty())
        out.append(row);
    return out;
}

Table::Table(QList<Column> columns)
    : m_columns(std::move(columns))
{
}

void Table::add(const QStringList &cells)
{
    QStringList row = cells;
    while (row.size() < m_columns.size())
        row.append(QString());
    m_rows.append(row);
}

QStringList Table::lines(int width, bool bold) const
{
    constexpr int kGap = 2;
    QList<int> widths;
    bool titled = false;
    for (int c = 0; c < m_columns.size(); ++c) {
        int w = cells(m_columns.at(c).title);
        titled = titled || w > 0;
        for (const QStringList &row : m_rows)
            w = qMax(w, cells(row.at(c)));
        widths.append(w);
    }
    if (width > 0) {
        int total = kGap * int(qMax<qsizetype>(0, m_columns.size() - 1));
        for (const int w : std::as_const(widths))
            total += w;
        // The flexible columns give way first, then the widest, never below 8 cells.
        for (const bool flexible : {true, false}) {
            for (int c = int(m_columns.size()) - 1; c >= 0 && total > width; --c) {
                if (m_columns.at(c).flexible != flexible || m_columns.at(c).right)
                    continue;
                const int cut = qMin(total - width, qMax(0, widths.at(c) - 8));
                widths[c] -= cut;
                total -= cut;
            }
        }
    }
    const auto draw = [&](const QStringList &row) {
        QString out;
        for (int c = 0; c < m_columns.size(); ++c) {
            const bool last = c == m_columns.size() - 1;
            const QString cell = width > 0 ? fitted(row.at(c), widths.at(c)) : row.at(c);
            out += last && !m_columns.at(c).right ? cell : padded(cell, widths.at(c), m_columns.at(c).right) + (last ? QString() : QString(kGap, QLatin1Char(' ')));
        }
        while (out.endsWith(QLatin1Char(' ')))
            out.chop(1);
        return out;
    };
    QStringList out;
    if (titled) {
        QStringList titles;
        for (const Column &c : m_columns)
            titles.append(c.title);
        const QString head = draw(titles);
        out.append(bold ? QStringLiteral("\x1b[1m") + head + QStringLiteral("\x1b[0m") : head);
    }
    for (const QStringList &row : m_rows)
        out.append(draw(row));
    return out;
}

Terminal::Terminal()
{
    setup(QStringLiteral("auto"), false);
}

Terminal &Terminal::get()
{
    static Terminal terminal;
    return terminal;
}

void Terminal::setup(const QString &color, bool quiet)
{
    m_outTty = ::isatty(STDOUT_FILENO) == 1;
    m_canAsk = ::isatty(STDIN_FILENO) == 1 && ::isatty(STDERR_FILENO) == 1;
    m_utf8 = qstrcmp(::nl_langinfo(CODESET), "UTF-8") == 0;
    m_quiet = quiet;
    const bool plain = !qEnvironmentVariableIsEmpty("NO_COLOR") || qEnvironmentVariable("TERM") == QLatin1String("dumb");
    m_effects = color == QLatin1String("always") || (color != QLatin1String("never") && m_outTty && !plain);
}

int Terminal::width() const
{
    if (!m_outTty)
        return 0;
    winsize size{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col >= 20)
        return size.ws_col;
    return kNoTerminal;
}

int Terminal::textWidth() const
{
    return m_outTty ? qMin(width(), kReadable) : kNoTerminal;
}

void Terminal::line(const QString &text)
{
    endProgress();
    write(stdout, text + QLatin1Char('\n'));
}

void Terminal::note(const QString &text)
{
    if (m_quiet)
        return;
    paragraph(text);
}

void Terminal::error(const QString &text)
{
    endProgress();
    fflush(stdout);
    const QStringList rows = wrapped(text, ::isatty(STDERR_FILENO) == 1 ? textWidth() : 0);
    write(stderr, rows.join(QLatin1Char('\n')) + QLatin1Char('\n'));
}

void Terminal::paragraph(const QString &text, int indent)
{
    for (const QString &part : text.split(QLatin1Char('\n'))) {
        const QStringList rows = wrapped(QString(indent, QLatin1Char(' ')) + part, m_outTty ? textWidth() : 0, indent);
        for (int i = 0; i < rows.size(); ++i)
            line(i == 0 && indent > 0 ? QString(indent, QLatin1Char(' ')) + rows.at(i).trimmed() : rows.at(i));
    }
}

void Terminal::table(const Table &table)
{
    for (const QString &row : table.lines(width(), m_effects))
        line(row);
}

void Terminal::names(const QStringList &names, int indent)
{
    if (m_outTty) {
        paragraph(names.join(QLatin1Char(' ')), indent);
        return;
    }
    for (const QString &n : names)
        line(QString(indent, QLatin1Char(' ')) + n);
}

void Terminal::fact(const QString &label, const QString &value)
{
    if (value.isEmpty())
        return;
    const QString head = QStringLiteral("  ") + padded(label, 18) + QLatin1Char(' ');
    const QStringList rows = wrapped(value, m_outTty ? qMax(20, textWidth() - cells(head)) : 0);
    for (int i = 0; i < rows.size(); ++i)
        line((i == 0 ? head : QString(cells(head), QLatin1Char(' '))) + rows.at(i));
}

QString Terminal::bold(const QString &text) const
{
    return m_effects ? QStringLiteral("\x1b[1m") + text + QStringLiteral("\x1b[0m") : text;
}

QString Terminal::dim(const QString &text) const
{
    return m_effects ? QStringLiteral("\x1b[2m") + text + QStringLiteral("\x1b[0m") : text;
}

QString readAnswer(const QString &typed)
{
    const QString word = typed.trimmed().toLower();
    if (word == QLatin1String("y") || word == QLatin1String("yes") || word == QLatin1String("o") || word == QLatin1String("oui"))
        return QStringLiteral("yes");
    if (word == QLatin1String("n") || word == QLatin1String("no") || word == QLatin1String("non"))
        return QStringLiteral("no");
    return {};
}

namespace {
// One line typed; nullopt at the end of the input (Ctrl+D).
std::optional<QString> typedLine()
{
    QByteArray bytes;
    char c = 0;
    while (true) {
        const ssize_t n = ::read(STDIN_FILENO, &c, 1);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return bytes.isEmpty() ? std::nullopt : std::optional(QString::fromLocal8Bit(bytes));
        if (c == '\n')
            return QString::fromLocal8Bit(bytes);
        if (bytes.size() < 4096)
            bytes.append(c);
    }
}

// What was typed before the question was there is no answer to it. A pipe is never asked (canAsk).
void forgetTyped()
{
    ::tcflush(STDIN_FILENO, TCIFLUSH);
}
} // namespace

Answer Terminal::ask(const QString &question, bool yes)
{
    endProgress();
    if (!m_canAsk)
        return Answer::None;
    fflush(stdout);
    const QString letters = yes ? Grassland::tr("[Y/n]") : Grassland::tr("[y/N]");
    for (int tries = 0; tries < 3; ++tries) {
        forgetTyped();
        write(stderr, Grassland::tr("%1 %2: ").arg(question, letters));
        fflush(stderr);
        const std::optional<QString> typed = typedLine();
        if (!typed) {
            write(stderr, QStringLiteral("\n"));
            return Answer::No;
        }
        if (typed->trimmed().isEmpty())
            return yes ? Answer::Yes : Answer::No;
        const QString answer = readAnswer(*typed);
        if (!answer.isEmpty())
            return answer == QLatin1String("yes") ? Answer::Yes : Answer::No;
    }
    return Answer::No;
}

int Terminal::choose(const QString &question, int count, int suggested)
{
    endProgress();
    if (!m_canAsk)
        return 0;
    fflush(stdout);
    for (int tries = 0; tries < 3; ++tries) {
        forgetTyped();
        write(stderr, suggested > 0 ? Grassland::tr("%1 [%2]: ").arg(question).arg(suggested) : Grassland::tr("%1: ").arg(question));
        fflush(stderr);
        const std::optional<QString> typed = typedLine();
        if (!typed) {
            write(stderr, QStringLiteral("\n"));
            return 0;
        }
        if (typed->trimmed().isEmpty())
            return suggested;
        if (readAnswer(*typed) == QLatin1String("no"))
            return 0;
        bool ok = false;
        const int n = typed->trimmed().toInt(&ok);
        if (ok && n >= 1 && n <= count)
            return n;
    }
    return 0;
}

QString horizon(double done, int width, bool utf8)
{
    if (width <= 0)
        return {};
    const int filled = done < 0 ? 0 : int(std::floor(qBound(0.0, done, 1.0) * width));
    return QString(filled, utf8 ? QChar(0x2501) : QLatin1Char('=')) + QString(width - filled, utf8 ? QChar(0x2500) : QLatin1Char('-'));
}

void Terminal::progress(const QString &stage, double done, const QString &count)
{
    if (!m_outTty) {
        if (stage != m_stage)
            note(stage);
        m_stage = stage;
        return;
    }
    m_stage = stage;
    if (m_quiet)
        return;
    const QString share = done < 0 ? QString() : Grassland::tr("%1%").arg(int(std::floor(qBound(0.0, done, 1.0) * 100)));
    const QString words = share.isEmpty() || count.isEmpty() ? share + count : share + QStringLiteral("  ") + count;
    const int room = width() - 1;
    const int head = qMin(cells(stage), room / 2);
    const int bar = qBound(0, room - head - 2 - 2 - cells(words), 40);
    QString row = fitted(stage, head) + QStringLiteral("  ") + (bar >= 8 ? horizon(done, bar, m_utf8) + QStringLiteral("  ") : QString()) + words;
    write(stdout, QStringLiteral("\r\x1b[K") + fitted(row, room));
    fflush(stdout);
    m_drawn = true;
}

void Terminal::endProgress()
{
    if (m_drawn)
        write(stdout, QStringLiteral("\n"));
    m_drawn = false;
}

QString sizeText(qint64 bytes)
{
    return bytes < 0 ? QString() : QLocale().formattedDataSize(bytes, bytes < 1000 ? 0 : 1, QLocale::DataSizeSIFormat);
}

} // namespace grassfield::land
