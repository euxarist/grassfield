// Unit tests for apps/autoappearance.h (gtest): the Auto appearance schedule of Files and Preview.
#include "autoappearance.h"

#include <gtest/gtest.h>

using grassfield::apps::isDarkAppearance;

TEST(AutoAppearance, LightAndDarkIgnoreTheClock)
{
    EXPECT_FALSE(isDarkAppearance(QStringLiteral("light"), QTime(23, 0)));
    EXPECT_TRUE(isDarkAppearance(QStringLiteral("dark"), QTime(12, 0)));
    EXPECT_TRUE(isDarkAppearance(QStringLiteral("garbage"), QTime(12, 0)));
}

TEST(AutoAppearance, AutoIsDarkFromSevenInTheEveningToSevenInTheMorning)
{
    const QString a = QStringLiteral("auto");
    EXPECT_FALSE(isDarkAppearance(a, QTime(12, 0)));
    EXPECT_FALSE(isDarkAppearance(a, QTime(7, 0)));
    EXPECT_FALSE(isDarkAppearance(a, QTime(18, 59)));
    EXPECT_TRUE(isDarkAppearance(a, QTime(19, 0)));
    EXPECT_TRUE(isDarkAppearance(a, QTime(23, 59)));
    EXPECT_TRUE(isDarkAppearance(a, QTime(0, 0)));
    EXPECT_TRUE(isDarkAppearance(a, QTime(6, 59)));
}

// Every process re-reads the schedule on the wall clock's minute (UI audit of 2026-12-12, M2): the wait is what is left of the
// minute, never 0 and never more than a minute.
TEST(AutoAppearance, TheRecheckFallsOnTheMinute)
{
    using grassfield::apps::kAutoRecheckMs;
    using grassfield::apps::msToNextMinute;
    EXPECT_EQ(msToNextMinute(QTime(12, 0, 0, 0)), kAutoRecheckMs);
    EXPECT_EQ(msToNextMinute(QTime(12, 0, 30, 0)), 30000);
    EXPECT_EQ(msToNextMinute(QTime(12, 0, 59, 999)), 1);
    EXPECT_EQ(msToNextMinute(QTime(23, 59, 59, 500)), 500);
    for (int s = 0; s < 60; s += 7) {
        const int ms = msToNextMinute(QTime(8, 30, s, 250));
        EXPECT_GE(ms, 1);
        EXPECT_LE(ms, kAutoRecheckMs);
        EXPECT_EQ((s * 1000 + 250 + ms) % kAutoRecheckMs, 0) << s;
    }
}
