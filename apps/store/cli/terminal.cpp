#include "terminal.h"

#include "catalog.h"
#include "run.h"
#include "words.h"

#include <QLocale>

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <langinfo.h>
#include <optional>
#include <poll.h>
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
                if (m_columns.at(c).flexible != flexible || m_columns.at(c).right || m_columns.at(c).whole)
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
    m_stage.clear();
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

void Terminal::row(const QString &text)
{
    endProgress();
    write(stdout, text + QLatin1Char('\n'));
}

void Terminal::line(const QString &text)
{
    if (!m_outTty || cells(text) <= width()) {
        row(text);
        return;
    }
    int indent = 0;
    while (indent < text.size() && text.at(indent) == QLatin1Char(' '))
        ++indent;
    paragraph(text.mid(indent), indent);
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
            row(i == 0 && indent > 0 ? QString(indent, QLatin1Char(' ')) + rows.at(i).trimmed() : rows.at(i));
    }
}

void Terminal::table(const Table &table)
{
    for (const QString &r : table.lines(width(), m_effects))
        row(r);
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
// Before anything has changed, Ctrl+C at a question ends the command (130). After that it is a No, so that the command says what was done and
// what is left to do (GL6).
struct Kept {
    Kept()
    {
        if (changedAlready())
            interrupts.emplace();
    }
    std::optional<Interrupts> interrupts;
};

// One line typed; nullopt at the end of the input (Ctrl+D), or at Ctrl+C when it is kept.
std::optional<QString> typedLine(const Kept &kept)
{
    QByteArray bytes;
    char c = 0;
    while (true) {
        while (kept.interrupts) { // poll() comes back from a signal, read() does not
            pollfd typed{STDIN_FILENO, POLLIN, 0};
            const int ready = ::poll(&typed, 1, 200);
            if (Interrupts::asked())
                return std::nullopt;
            if (ready > 0)
                break;
        }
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
    const Kept kept;
    for (int tries = 0; tries < 3; ++tries) {
        forgetTyped();
        write(stderr, Grassland::tr("%1 %2: ").arg(question, letters));
        fflush(stderr);
        const std::optional<QString> typed = typedLine(kept);
        if (!typed) {
            write(stderr, QStringLiteral("\n"));
            return Answer::No;
        }
        if (typed->trimmed().isEmpty())
            return yes ? Answer::Yes : Answer::No;
        const QString answer = readAnswer(*typed);
        if (!answer.isEmpty())
            return answer == QLatin1String("yes") ? Answer::Yes : Answer::No;
        write(stderr, Grassland::tr("Type y or n.") + QLatin1Char('\n'));
    }
    return Answer::No;
}

int Terminal::choose(const QString &question, int count, int suggested, const QStringList &words)
{
    endProgress();
    if (!m_canAsk)
        return 0;
    fflush(stdout);
    const Kept kept;
    for (int tries = 0; tries < 3; ++tries) {
        forgetTyped();
        write(stderr, suggested > 0 ? Grassland::tr("%1 [%2]: ").arg(question).arg(suggested) : Grassland::tr("%1: ").arg(question));
        fflush(stderr);
        const std::optional<QString> typed = typedLine(kept);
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
        const QString word = typed->trimmed().toLower();
        if (words.count(word) == 1)
            return int(words.indexOf(word)) + 1;
        write(stderr, Grassland::tr("Type a number from 1 to %1, or n.").arg(count) + QLatin1Char('\n'));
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
    // Nothing to measure yet: the words have the whole line.
    const int head = qMin(cells(stage), done < 0 ? room : room / 2);
    const int bar = done < 0 ? 0 : qBound(0, room - head - 2 - 2 - cells(words), 40);
    const QString drawn = fitted(stage, head) + QStringLiteral("  ") + (bar >= 8 ? horizon(done, bar, m_utf8) + QStringLiteral("  ") : QString()) + words;
    write(stdout, QStringLiteral("\r\x1b[K") + fitted(drawn.trimmed(), room));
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
