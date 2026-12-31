// What Grassfield Phone makes of grassfield-connect's answers (docs/specs/phone.md): the phones, which of them the window speaks of, the people, and
// what is a number, a code or a name.
#include "phonelogic.h"

#include <gtest/gtest.h>

using namespace phone;

namespace {
QByteArray stateWith(const QByteArray &phones)
{
    return R"({"version":1,"phones":[)" + phones + "]}";
}
QByteArray one(const char *address, const char *name, bool calls, const char *link)
{
    return QByteArray(R"({"address":")") + address + R"(","name":")" + name + R"(","calls":)" + (calls ? "true" : "false") + R"(,"link":")" + link + R"("})";
}
QString of(const QByteArray &phones)
{
    return stateOf(linesOf(stateWith(phones)), true);
}
} // namespace

TEST(PhoneLogic, TheStateIsThatOfTheNearestToACall)
{
    EXPECT_EQ(stateOf({}, false), QStringLiteral("off"));
    EXPECT_EQ(of(""), QStringLiteral("none"));
    EXPECT_EQ(of(one("A", "Pixel", false, "open")), QStringLiteral("refused"));
    EXPECT_EQ(of(one("A", "Pixel", true, "away")), QStringLiteral("away"));
    EXPECT_EQ(of(one("A", "Pixel", true, "closed")), QStringLiteral("closed"));
    EXPECT_EQ(of(one("A", "Pixel", true, "opening")), QStringLiteral("opening"));
    EXPECT_EQ(of(one("A", "Pixel", true, "open")), QStringLiteral("ready"));
    EXPECT_EQ(of(one("A", "Pixel", true, "new word")), QStringLiteral("away")) << "a link this version does not know";
    const QList<Line> two = linesOf(stateWith(one("A", "Pixel", true, "away") + "," + one("B", "iPhone", true, "closed")));
    EXPECT_EQ(speaksOf(two)->name, QStringLiteral("iPhone"));
    EXPECT_EQ(stateOf(two, true), QStringLiteral("closed"));
}

TEST(PhoneLogic, AnAnswerIsData)
{
    EXPECT_TRUE(linesOf("").isEmpty());
    EXPECT_TRUE(linesOf("[1, 2]").isEmpty());
    EXPECT_TRUE(linesOf(R"({"version":2,"phones":[{"address":"A","name":"Pixel"}]})").isEmpty());
    EXPECT_TRUE(linesOf(stateWith(R"(4,"x",{"name":"no address"},{"address":"A"})")).isEmpty());
    EXPECT_TRUE(linesOf(stateWith(one("A", "Pixel", true, "open") + "," + QByteArray(300 * 1024, ' '))).isEmpty());
    EXPECT_EQ(linesOf(stateWith(one("A", "Pi\\u202exel\\n9", true, "open"))).first().name, QStringLiteral("Pi xel 9"));
    EXPECT_TRUE(peopleOf("{}").isEmpty());
    EXPECT_TRUE(peopleOf(R"([{"name":"Ama","number":"*21*0699#","phone":"A"},{"name":"","number":"112","phone":"A"},{"name":"Ama","number":"112"}])").isEmpty());
    QByteArray many = "[";
    for (int i = 0; i < 9; ++i)
        many += QByteArray(i ? "," : "") + R"({"name":"Ama","number":"699 00 00 0)" + QByteArray::number(i) + R"(","phone":"A"})";
    const QList<Person> people = peopleOf(many + "]");
    EXPECT_EQ(people.size(), 5);
    EXPECT_EQ(people.first(), (Person{QStringLiteral("Ama"), QStringLiteral("699 00 00 00"), QStringLiteral("A")}));
}

TEST(PhoneLogic, WhatIsANumber)
{
    for (const char *number : {"112", "15", "+237 6 99 12 34 56", "01.02.03.04.05", "(02) 9876-5432", "699123456"})
        EXPECT_FALSE(callable(QLatin1String(number)).isEmpty()) << number;
    for (const char *other : {"", "1", "42", "Ama", "699 12 a", "*#06#", "**21*699123456#", "123456789012345678", "6991\n*21#", "+", "tel:112"})
        EXPECT_TRUE(callable(QLatin1String(other)).isEmpty()) << other;
    for (const char *digits : {"", "6", "+237", "*#06#", "69 9-1"})
        EXPECT_TRUE(isDigits(QLatin1String(digits))) << digits;
    for (const char *name : {"a", "Ama 2", "+a"})
        EXPECT_FALSE(isDigits(QLatin1String(name))) << name;
}

TEST(PhoneLogic, TheSameNumberWithAndWithoutItsCountry)
{
    const QString whole = QStringLiteral("+237 6 99 12 34 56");
    EXPECT_TRUE(sameNumber(whole, QStringLiteral("699123456")));
    EXPECT_TRUE(sameNumber(QStringLiteral("0612345678"), QStringLiteral("+33 6 12 34 56 78")));
    EXPECT_TRUE(sameNumber(QStringLiteral("112"), QStringLiteral("112")));
    EXPECT_FALSE(sameNumber(whole, QStringLiteral("3456"))) << "the end of a number is not that number";
    EXPECT_FALSE(sameNumber(whole, QStringLiteral("699123457")));
    EXPECT_FALSE(sameNumber(QString(), QString()));
}
