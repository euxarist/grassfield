#include "find.h"

#include "session.h"

#include <QElapsedTimer>

#include <climits>
#include <cstdint>

namespace terminal {

QStringList caseForms(const QString &needle)
{
    // A to Z in lower case: their case does not count for the library, and two forms that differ by it alone would find the same.
    const auto plain = [](QString text) {
        for (QChar &c : text) {
            if (c.unicode() < 0x80)
                c = c.toLower();
        }
        return text;
    };
    QList<qsizetype> others;
    for (qsizetype i = 0; i < needle.size(); ++i) {
        if (needle.at(i).unicode() >= 0x80 && needle.at(i).toLower() != needle.at(i).toUpper())
            others << i;
    }
    QStringList out{plain(needle)};
    const auto add = [&](const QString &form) {
        if (const QString text = plain(form); !out.contains(text))
            out << text;
    };
    if (others.size() <= 2) {
        for (int mixture = 0; mixture < 1 << others.size(); ++mixture) {
            QString form = needle;
            for (qsizetype i = 0; i < others.size(); ++i) {
                QChar &c = form[others.at(i)];
                c = mixture >> i & 1 ? c.toUpper() : c.toLower();
            }
            add(form);
        }
        return out;
    }
    QString lower = needle, upper = needle;
    for (const qsizetype i : std::as_const(others)) {
        lower[i] = needle.at(i).toLower();
        upper[i] = needle.at(i).toUpper();
    }
    QString first = lower, words = lower;
    for (qsizetype i = 0, started = 0; i < needle.size(); ++i) {
        if (!needle.at(i).isLetter() || (i > 0 && needle.at(i - 1).isLetterOrNumber()))
            continue;
        words[i] = upper.at(i);
        if (!started++)
            first[i] = upper.at(i);
    }
    add(lower);
    add(upper);
    add(first);
    add(words);
    return out;
}

void Find::look(const QString &needle)
{
    const QStringList forms = needle.isEmpty() ? QStringList() : caseForms(needle);
    m_step = 1; // to the most recent match, as soon as there is one
    m_count = 0;
    m_index = -1;
    if (forms == m_forms)
        return; // what was found stays
    clear();
    m_forms = forms;
    for (const QString &form : forms) {
        GhosttySearch search = nullptr;
        if (ghostty_search_new(nullptr, &search, m_session->engine()) != GHOSTTY_SUCCESS)
            continue;
        const QByteArray bytes = form.toUtf8();
        const GhosttyString s{reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size())};
        // Of several searches, each goes over its own matches to find the one to show: only that one scrolls the view (show()).
        const GhosttySearchScroll scroll = forms.size() == 1 ? GHOSTTY_SEARCH_SCROLL_IF_NEEDED : GHOSTTY_SEARCH_SCROLL_NONE;
        ghostty_search_set(search, GHOSTTY_SEARCH_OPT_SELECT_SCROLL, &scroll);
        ghostty_search_set(search, GHOSTTY_SEARCH_OPT_NEEDLE, &s);
        m_searches.push_back(search);
    }
}

void Find::clear()
{
    for (GhosttySearch search : m_searches)
        ghostty_search_free(search);
    m_searches.clear();
    m_forms.clear();
    m_chosen = -1;
}

bool Find::work(int ms)
{
    QElapsedTimer clock;
    clock.start();
    bool all = true;
    for (GhosttySearch search : m_searches) {
        GhosttySearchStatus status = GHOSTTY_SEARCH_STATUS_FEED_REQUIRED;
        bool fed = false;
        do {
            if (status == GHOSTTY_SEARCH_STATUS_FEED_REQUIRED || !fed) {
                Session::Hold hold(m_session);
                ghostty_search_feed(search);
                fed = true;
            }
            if (ghostty_search_tick(search, &status) != GHOSTTY_SUCCESS)
                break;
        } while (status != GHOSTTY_SEARCH_STATUS_COMPLETE && clock.elapsed() < ms);
        all = all && status == GHOSTTY_SEARCH_STATUS_COMPLETE;
    }
    Session::Hold hold(m_session);
    if (m_searches.size() == 1) {
        GhosttySearch search = m_searches.front();
        if (m_step != 0) {
            const bool there = (m_step > 0 ? ghostty_search_select_next : ghostty_search_select_prev)(search) == GHOSTTY_SUCCESS;
            if (there || all)
                m_step = 0;
        }
    } else if (all && m_step != 0) {
        // Which of several matches is the next one is known when every search has gone through everything.
        choose(m_step > 0);
        m_step = 0;
    }
    size_t total = 0;
    for (GhosttySearch search : m_searches) {
        size_t n = 0;
        ghostty_search_get(search, GHOSTTY_SEARCH_DATA_TOTAL_MATCHES, &n);
        total += n;
    }
    m_count = int(qMin(total, size_t(INT_MAX)));
    if (m_searches.size() == 1)
        m_index = int(qMin(at(0) + 1, size_t(INT_MAX))) - 1;
    else if (all)
        m_index = chosenIndex();
    return all;
}

size_t Find::at(size_t i) const
{
    size_t index = 0;
    return ghostty_search_get(m_searches.at(i), GHOSTTY_SEARCH_DATA_SELECTED_INDEX, &index) == GHOSTTY_SUCCESS ? index : SIZE_MAX;
}

Find::Place Find::place(size_t i) const
{
    GhosttySelection match{};
    GhosttyPointCoordinate point{};
    if (ghostty_search_get(m_searches.at(i), GHOSTTY_SEARCH_DATA_SELECTED_MATCH, &match) != GHOSTTY_SUCCESS
        || ghostty_terminal_point_from_grid_ref(m_session->engine(), &match.start, GHOSTTY_POINT_TAG_SCREEN, &point) != GHOSTTY_SUCCESS)
        return {};
    return {qint64(point.y), int(point.x)};
}

// One match further in a search's own list. False at its end: the library would start again from the other one, and it stays where it was.
bool Find::move(size_t i, bool older)
{
    const auto go = [this, i](bool back) { return (back ? ghostty_search_select_next : ghostty_search_select_prev)(m_searches.at(i)) == GHOSTTY_SUCCESS; };
    const size_t before = at(i);
    if (!go(older))
        return false;
    const size_t now = at(i);
    if (before == SIZE_MAX || (older ? now > before : now < before))
        return true;
    if (now != before)
        go(!older);
    return false;
}

// To a search's first match past `from`, in one direction; false when it has none there.
bool Find::pass(size_t i, bool older, const Place &from)
{
    const auto past = [&] { return at(i) != SIZE_MAX && (older ? place(i) < from : from < place(i)); };
    if (at(i) == SIZE_MAX && !older)
        pass(i, true, from); // it starts from its most recent one
    while (!past()) {
        if (!move(i, older))
            return false;
    }
    return true;
}

// Every search stands at its match next to the chosen one: the next is the nearest of theirs, a step or two from where they are.
void Find::choose(bool older)
{
    for (GhosttySearch search : m_searches)
        ghostty_search_feed(search); // the program may have written since
    const Place from = m_chosen >= 0 ? place(size_t(m_chosen)) : Place();
    int best = -1;
    Place there;
    const auto offer = [&](size_t i, bool nearest) {
        const Place p = place(i);
        if (p.row >= 0 && (best < 0 || (nearest ? there < p : p < there))) {
            best = int(i);
            there = p;
        }
    };
    if (from.row >= 0) {
        for (size_t i = 0; i < m_searches.size(); ++i) {
            if (pass(i, older, from))
                offer(i, older);
        }
    }
    if (best < 0) {
        const bool round = from.row >= 0; // past the last one: every search stands at that end, and goes on from the other one
        for (size_t i = 0; i < m_searches.size(); ++i) {
            if (round)
                (older ? ghostty_search_select_next : ghostty_search_select_prev)(m_searches[i]);
            else if (at(i) == SIZE_MAX)
                move(i, true); // the first time: to its most recent one
            else
                while (move(i, false)) { }
            offer(i, older || !round);
        }
    }
    m_chosen = best;
    if (best >= 0)
        show(there);
}

void Find::show(const Place &place)
{
    GhosttyTerminalScrollbar bar{};
    ghostty_terminal_get(m_session->engine(), GHOSTTY_TERMINAL_DATA_SCROLLBAR, &bar);
    const qint64 top = qint64(bar.offset), rows = qint64(bar.len);
    if (place.row >= top && place.row < top + rows)
        return;
    GhosttyTerminalScrollViewport to{};
    to.tag = GHOSTTY_TERMINAL_SCROLL_VIEWPORT_ROW;
    to.value.row = size_t(qMax(qint64(0), place.row - rows / 2));
    ghostty_terminal_scroll_viewport(m_session->engine(), to);
}

int Find::chosenIndex() const
{
    const Place chosen = m_chosen >= 0 ? place(size_t(m_chosen)) : Place();
    if (chosen.row < 0)
        return -1;
    size_t newer = 0;
    for (size_t i = 0; i < m_searches.size(); ++i) {
        size_t n = at(i);
        if (n == SIZE_MAX) // what it found came after the choice
            ghostty_search_get(m_searches.at(i), GHOSTTY_SEARCH_DATA_TOTAL_MATCHES, &n);
        else if (int(i) != m_chosen && chosen < place(i))
            ++n;
        newer += n;
    }
    return int(qMin(newer, size_t(INT_MAX)));
}

QList<RowSpan> Find::visible() const
{
    QList<RowSpan> out;
    GhosttyTerminal engine = m_session->engine();
    const int columns = m_session->columns(), rows = m_session->rows();
    for (size_t s = 0; s < m_searches.size(); ++s) {
        GhosttySearch search = m_searches[s];
        ghostty_search_feed(search);
        GhosttySelectionBuffer buffer{};
        ghostty_search_get(search, GHOSTTY_SEARCH_DATA_VIEWPORT_MATCHES, &buffer);
        if (buffer.len == 0)
            continue;
        std::vector<GhosttySelection> found(buffer.len);
        buffer.ptr = found.data();
        buffer.cap = found.size();
        if (ghostty_search_get(search, GHOSTTY_SEARCH_DATA_VIEWPORT_MATCHES, &buffer) != GHOSTTY_SUCCESS)
            continue;
        GhosttySelection chosen{};
        const bool hasChosen = (m_searches.size() == 1 || int(s) == m_chosen) && ghostty_search_get(search, GHOSTTY_SEARCH_DATA_SELECTED_MATCH, &chosen) == GHOSTTY_SUCCESS;
        for (size_t i = 0; i < qMin(buffer.len, found.size()); ++i) {
            GhosttyPointCoordinate a{}, b{};
            const bool from = ghostty_terminal_point_from_grid_ref(engine, &found[i].start, GHOSTTY_POINT_TAG_VIEWPORT, &a) == GHOSTTY_SUCCESS;
            const bool to = ghostty_terminal_point_from_grid_ref(engine, &found[i].end, GHOSTTY_POINT_TAG_VIEWPORT, &b) == GHOSTTY_SUCCESS;
            if (!from && !to)
                continue;
            if (!from) // it begins above the view
                a = {0, 0};
            if (!to) // and may end below it
                b = {uint16_t(columns - 1), uint32_t(rows - 1)};
            bool same = false;
            if (hasChosen)
                ghostty_terminal_selection_equal(engine, &found[i], &chosen, &same);
            for (int y = int(a.y); y <= int(b.y) && y < rows; ++y)
                out << RowSpan{y, y == int(a.y) ? int(a.x) : 0, y == int(b.y) ? int(b.x) : columns - 1, same};
        }
    }
    return out;
}

} // namespace terminal
