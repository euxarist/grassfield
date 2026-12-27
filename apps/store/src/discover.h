// What Discover shows without anyone's selection (ADR-0107, docs/specs/store.md SR2, SR4): the category cards with their three
// apps, the apps updated recently, and the one row of the built-in Discover. Pure: the model in, plain values out.
#pragma once

#include "storemodel.h"

#include <QDate>
#include <QLocale>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace grassfield::store::discover {

// The well-known free applications of a category (by its symbol, "category-graphics"…), the best known first: their AppStream
// ids, or several spellings of one application's separated by "|" (Arch and Flathub name some differently). Compared
// without case and without a trailing ".desktop". Empty for a category that is none of the nine.
QStringList wellKnown(const QString &symbol);

// The cards: {id, title, symbol, count, icons}, in the categories' order; a category without an app is left out. `icons`: the
// file URLs of up to `perCard` apps that have one: the catalog's own entries first, then the well-known ones, then the
// others by name; an app stands on one card only. An app is on a card only when the Store offers it here.
QVariantList categoryCards(const QList<StoreApp> &apps, const QList<CatalogCategory> &categories, const QString &language, int perCard = 3);

// "Recently Updated": the apps with the newest release their AppStream data dates at most `days` before `today` and never after
// it, the newest first, then by name; at most `limit`. Each is a summary with `version` and `date` (the day as `locale` writes
// it, without the year in the year of `today`). Only a repository app or a Flatpak with an icon; of the apps released together
// (the same version on the same day: a suite), the first only.
QVariantList recentlyUpdated(const QList<StoreApp> &apps, const QList<AppStreamComponent> &appstream, const QList<AppStreamComponent> &flathub,
                             const QDate &today, const QString &language, const QLocale &locale, int limit = 6, int days = 120);

// Discover while there is no catalog (SR2): one row, the games, at most `perRow` of them, the well-known first. No block when
// the Store offers no game.
QVariantMap builtIn(const QList<StoreApp> &apps, const QList<CatalogCategory> &categories, const QString &language, int perRow = 6);

} // namespace grassfield::store::discover
