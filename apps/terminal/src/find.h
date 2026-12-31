// Find in what a pane holds (docs/specs/terminal.md TM17). The library's search takes the case of the letters A to Z as one and compares
// every other letter as it is: a word with other letters is looked for in each of the forms people write it in, by a search each, and
// their matches are gone through as one list.
#pragma once

#include <ghostty/vt.h>

#include <QList>
#include <QString>

#include <vector>

namespace terminal {

class Session;
struct RowSpan;

// The forms of `needle` to look for, each once, the letters A to Z in lower case: every mixture of cases when it has one or two other
// letters; else as it is typed, in lower case, in capitals, with a capital at its start, with one at the start of each word.
QStringList caseForms(const QString &needle);

class Find
{
public:
    explicit Find(const Session *session) : m_session(session) {}
    ~Find() { clear(); }
    Find(const Find &) = delete;
    Find &operator=(const Find &) = delete;

    // What to look for, nothing for an empty text; the most recent match is chosen as soon as it is known. The session is held.
    void look(const QString &needle);
    bool looking() const { return !m_searches.empty(); }
    // To the next older match, or the next newer one, as soon as there is one.
    void step(bool older) { m_step = older ? 1 : -1; }
    // Some of the work, about `ms` of it; true when nothing is left to look through. It holds the session where it must.
    bool work(int ms);
    int count() const { return m_count; }
    int index() const { return m_index; } // of the chosen match, 0 for the most recent; -1 for none
    QList<RowSpan> visible() const;       // the session is held
    // The searches go. Under the session's lock, or once nobody else reads its terminal.
    void clear();

private:
    struct Place {
        qint64 row = -1;
        int column = 0;
        bool operator<(const Place &o) const { return row != o.row ? row < o.row : column < o.column; }
    };
    size_t at(size_t i) const;    // the place of a search in its own matches, SIZE_MAX for none
    Place place(size_t i) const;  // of its match, from the top of the history
    bool move(size_t i, bool older);
    bool pass(size_t i, bool older, const Place &from);
    void choose(bool older);
    void show(const Place &place);
    int chosenIndex() const;

    const Session *m_session;
    QStringList m_forms;
    std::vector<GhosttySearch> m_searches;
    int m_chosen = -1; // the search that has the chosen match, when there are several
    int m_step = 0;
    int m_count = 0, m_index = -1;
};

} // namespace terminal
