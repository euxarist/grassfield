// A CalDAV server: finding the person's calendars from the address they gave (RFC 6764), then reading what changed in one (RFC 4791).
// Read only: nothing here writes on a server.
#pragma once

#include "state.h"
#include "web.h"

#include <QDate>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace grassfield::agenda::caldav {

struct Found {
    QString href; // whole
    QString name, token;
};

// From where the person said to the home of their calendars. `web` is signed in to that server.
Web::Said discover(Web &web, const QUrl &given, QUrl *home, QStringList *me);
// The calendars of the home that hold events, kMostCalendars at most.
Web::Said list(Web &web, const QUrl &home, QList<Found> *calendars);
// Brings `events` up to date for the days kept around `today`: the objects that are new or changed are read, and no other. Untouched when it
// is not Ok. `room`: the bytes that may be kept; what does not fit is left out, and marked (Item::cut).
Web::Said update(Web &web, const Found &calendar, const QStringList &me, const QDate &today, qint64 room, Events *events);

} // namespace grassfield::agenda::caldav
