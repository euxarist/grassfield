// What Grassfield Phone makes of the answers of grassfield-connect (org.grassfield.Connect1; docs/specs/phone.md): pure functions, tested
// without a bus. The names come from a phone: each is shown as plain text, never read as markup.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace phone {

// A phone paired in Bluetooth that has calls to give.
struct Line
{
    QString address;
    QString name;
    // Its calls show here (Settings › Connect), and whether they come now: "away", "opening", "closed" or "open".
    bool allowed = false;
    QString link;
    // It gives its contacts.
    bool names = true;

    bool ready() const { return allowed && link == QLatin1String("open"); }
    bool operator==(const Line &o) const
    {
        return address == o.address && name == o.name && allowed == o.allowed && link == o.link && names == o.names;
    }
};

// Somebody who can be called, and the phone that has their number.
struct Person
{
    QString name;
    QString number;
    QString phone;

    bool operator==(const Person &o) const { return name == o.name && number == o.number && phone == o.phone; }
};

QList<Line> linesOf(const QByteArray &state);
QList<Person> peopleOf(const QByteArray &people);

// What the window shows: "off" (nobody answers: Connect is off), "none" (no phone), "refused" (their calls are switched off here), "away",
// "closed" (near, and its calls do not come), "opening" or "ready". The best of the phones says it.
QString stateOf(const QList<Line> &lines, bool on);
// The phone that this state speaks of; null for "off" and "none".
const Line *speaksOf(const QList<Line> &lines);

// The number as grassfield-connect takes it (dialable(), bridges/connect/src/Calls.cpp), and "" for anything else: a name, or a code, which
// "*" and "#" make.
QString callable(const QString &typed);
// Digits and what is written between them, "*" and "#" too: the keypad's doing, not a name.
bool isDigits(const QString &typed);
// "+237 6 99 12 34 56" and "699123456" are the same person's.
bool sameNumber(const QString &a, const QString &b);

} // namespace phone
