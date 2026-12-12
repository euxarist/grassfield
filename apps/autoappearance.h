// Appearance of the Grassfield apps for the stored `appearance` setting (shared by Files and Preview; the shell and Settings use
// ui/Grassfield/Ui/AutoAppearance.js, the same rule). "light" is light, "auto" follows a fixed schedule (no location
// service: dark at night by the local clock), anything else is dark. The hours are the tokens `autoAppearance.darkFromHour` and
// `darkToHour` of ui/tokens/tokens.json (tests/shell/auto_appearance_tokens.sh keeps this copy equal to them).
#pragma once

#include <QString>
#include <QTime>
#include <QTimer>

#include <algorithm>

namespace grassfield::apps {

inline constexpr int kAutoDarkFromHour = 19;
inline constexpr int kAutoDarkToHour = 7;
// How often an app with "auto" re-evaluates the schedule (minute resolution, `autoAppearance.recheckInterval`).
inline constexpr int kAutoRecheckMs = 60000;

// Milliseconds from `now` to the next whole minute of the wall clock, at least 1. Every process with "auto" re-reads the schedule
// on the minute, not each minute from its own start, so the shell and the apps change appearance in the same second (UI audit
// of 2026-12-12, M2: up to 60 s apart). ui/Grassfield/Ui/AutoAppearance.js msToNextMinute is the same rule for QML.
inline int msToNextMinute(const QTime &now)
{
    return std::max(1, kAutoRecheckMs - (now.second() * 1000 + now.msec()));
}

// Arms `timer` once for the next whole minute; its timeout handler calls this again before re-reading the schedule.
inline void armOnTheMinute(QTimer &timer)
{
    timer.setSingleShot(true);
    timer.start(msToNextMinute(QTime::currentTime()));
}

inline bool nightAt(const QTime &time, int darkFrom = kAutoDarkFromHour, int darkTo = kAutoDarkToHour)
{
    if (darkFrom == darkTo)
        return false;
    const double h = time.hour() + time.minute() / 60.0;
    return darkFrom < darkTo ? (h >= darkFrom && h < darkTo) : (h >= darkFrom || h < darkTo);
}

inline bool isDarkAppearance(const QString &setting, const QTime &now)
{
    if (setting == QLatin1String("light"))
        return false;
    if (setting == QLatin1String("auto"))
        return nightAt(now);
    return true;
}

} // namespace grassfield::apps
