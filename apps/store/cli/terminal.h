// What `grassland` writes in a terminal (docs/specs/grassland.md GL3 to GL5): plain lines, tables that fit the width, the questions, and
// the horizon line, the one form of progress. Bold and dim are its only effects, and they carry nothing the words do not say. In a pipe
// the text is plain, whole (nothing is cut) and progress is one line per stage. Third-party text goes through clean().
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace grassfield::land {

// Third-party text for a terminal: control, format and escape characters removed, one line (catalog.h cleanPlainText).
QString clean(const QString &text, int limit = 400);

// The cells a text takes in a terminal (wcwidth: two for a wide character, none for a combining one), and the text cut to
// `width` cells, with an ellipsis.
int cells(const QString &text);
QString fitted(const QString &text, int width);
QString padded(const QString &text, int width, bool right = false);
// `text` in lines of at most `width` cells, broken at its spaces; the lines after the first start with `indent` spaces.
QStringList wrapped(const QString &text, int width, int indent = 0);

struct Column {
    QString title;
    bool right = false;    // numbers
    bool flexible = false; // cut first when the table is too wide (the last one: a summary)
    bool whole = false;    // never cut: a name the person types
};
class Table
{
public:
    explicit Table(QList<Column> columns);
    void add(const QStringList &cells);
    bool isEmpty() const { return m_rows.isEmpty(); }
    // The rows, the titles first unless every title is "", at most `width` cells wide (0: no limit, nothing cut).
    QStringList lines(int width, bool bold = false) const;

private:
    QList<Column> m_columns;
    QList<QStringList> m_rows;
};

enum class Answer { No, Yes, None }; // None: nobody can answer

class Terminal
{
public:
    static Terminal &get();
    // The streams as they are: --color (auto, always, never) and -q come before anything is written.
    void setup(const QString &color, bool quiet);

    bool canAsk() const { return m_canAsk; }
    bool outIsTerminal() const { return m_outTty; }
    int width() const;      // of the terminal; 0 in a pipe (no limit)
    int textWidth() const;  // for running text: the width, 100 at most, 80 in a pipe

    void line(const QString &text = QString()); // the answer: standard output; longer than the terminal, on several lines, cut at its spaces
    void note(const QString &text);             // what is being done: standard output, not with -q
    void error(const QString &text);            // standard error
    void paragraph(const QString &text, int indent = 0);
    void table(const Table &table);
    void names(const QStringList &names, int indent = 2); // on as few lines as they take; one a line in a pipe
    void fact(const QString &label, const QString &value); // "  Version            162.0.2"; nothing without a value
    QString bold(const QString &text) const;
    QString dim(const QString &text) const;

    // A question answered by a word; `yes`: what Return answers. None without a terminal to answer in.
    Answer ask(const QString &question, bool yes = false);
    // A choice between 1 and `count`; `suggested` (1 to count, 0 for none) is what Return answers. `words`: what each is called in the table,
    // taken as well as its number. 0: none was made.
    int choose(const QString &question, int count, int suggested, const QStringList &words = {});

    // The horizon line: `done` between 0 and 1 (below 0: not known yet, the words alone), and what it counts in words ("40 of 88 MB"). Each
    // call redraws it; in a pipe only a new `stage` is written.
    void progress(const QString &stage, double done, const QString &count);
    void endProgress();

private:
    Terminal();
    void row(const QString &text); // one line, as it is
    bool m_outTty = false, m_canAsk = false, m_effects = false, m_quiet = false, m_utf8 = true, m_drawn = false;
    QString m_stage;
};

// y, yes, o, oui: yes; n, no, non: no; "" when it is neither (GL2: the same words in both languages).
QString readAnswer(const QString &typed);
// The horizon line itself: `width` cells, the part done heavier than what is left ("" for an unknown share).
QString horizon(double done, int width, bool utf8 = true);
// A size as the Store writes it ("92.8 MB"), "" below 0.
QString sizeText(qint64 bytes);

} // namespace grassfield::land
