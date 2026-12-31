// What the agenda keeps (ADR-0113; ADR-0020's table), for the person only (0700, 0600) and written whole or not at all, in
// $XDG_STATE_HOME/grassfield/agenda: `accounts.json`, and one file for the events of each calendar that is shown. Never a password nor a
// subscribed address: those are in the Vault. Two programs at once take turns: every change reads the file again under a lock.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace grassfield::agenda {

constexpr int kMostAccounts = 20;
constexpr int kMostCalendars = 50; // of one account

struct Calendar {
    QString id;
    QString name;
    QString href; // caldav: its address on the server
    bool shown = true;
};

struct Account {
    QString id;
    QString kind; // caldav, address, file
    QString name;
    QString host;    // "" for a file
    QString user;    // the person's name there; for an address, the account it is the calendar of, when it says so
    QString address; // caldav: where the person said; file: its path. Never an "address" account's
    QString home;    // caldav: where its calendars are
    QStringList me;  // the person's own addresses there, in small letters
    QString state = QStringLiteral("never"); // ok, refused, unreachable, unreadable, locked, never
    qint64 read = 0;  // the last reading that went well, ms
    qint64 tried = 0; // the last one
    int turn = 0;     // one more at each reading that is saved: whether another one came in between
    QList<Calendar> calendars;
};

struct State {
    QList<Account> accounts;

    Account *find(const QString &id);
};

struct Item { // one object of a CalDAV calendar, or the whole of an address or a file
    QString href;
    QString etag;
    QByteArray text; // what reduce() keeps of it
    bool cut = false; // something of it is missing
};
struct Events {
    QString token; // the calendar's own mark: unchanged, nothing has to be asked
    QString day;   // the day it was read for: the days that are kept move with it
    QList<Item> items;
};

State readState();
// False when it could not be saved. A file that cannot be read is put aside with the date in its name, never written over.
bool updateState(const std::function<void(State &)> &change);

// Nothing when there are none, or when they do not read: hasEvents() tells.
bool hasEvents(const QString &account, const QString &calendar);
std::optional<Events> readEvents(const QString &account, const QString &calendar);
bool writeEvents(const QString &account, const QString &calendar, const Events &events);
// Removes the events of every calendar that is not shown any more, or whose account is gone.
void forgetTheRest(const State &state);

} // namespace grassfield::agenda
