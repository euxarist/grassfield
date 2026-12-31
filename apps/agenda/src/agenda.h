// What grassfield-agenda does (ADR-0113; docs/specs/agenda.md): one function per verb, one JSON object for each.
#pragma once

#include <QDate>
#include <QJsonObject>
#include <QString>

namespace grassfield::agenda {

QJsonObject accounts();
QJsonObject add(const QJsonObject &request);
QJsonObject remove(const QString &account);
QJsonObject show(const QString &account, const QString &calendar, bool on);
// `account`: "" for all of them. `asked`: a person asked for it, so the Vault may ask to be unlocked and a refused account is tried again.
QJsonObject refresh(const QString &account, bool asked);
QJsonObject events(const QDate &from, int days); // from what is kept, without the network or the Vault

// The two that this program runs itself, one process for each account (child.h).
QJsonObject refreshOne(const QString &account, bool asked);
QJsonObject eventsOne(const QString &account, const QDate &from, int days);

} // namespace grassfield::agenda
