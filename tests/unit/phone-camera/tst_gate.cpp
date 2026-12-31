// Who gets in (apps/phone-camera/src/gate.cpp, ADR-0119): the token of the address, the one phone, and when it is over.
#include "bounds.h"
#include "gate.h"

#include <gtest/gtest.h>

#include <QSet>

using namespace grassfield::phonecamera;

TEST(Words, LongAndNeverTheSame)
{
    QSet<QByteArray> seen;
    for (int i = 0; i < 1000; ++i) {
        const QByteArray word = randomWord();
        EXPECT_EQ(word.size(), 32);
        for (const char c : word)
            EXPECT_TRUE((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_');
        seen.insert(word);
    }
    EXPECT_EQ(seen.size(), 1000);
    EXPECT_TRUE(sameWord("abc", "abc"));
    for (const char *other : {"", "ab", "abd", "abcd", "ABC"})
        EXPECT_FALSE(sameWord("abc", other));
    EXPECT_FALSE(sameWord("", ""));
}

TEST(Gate, TheTokenOfTheAddress)
{
    const Gate gate("token", 0);
    EXPECT_EQ(gate.wordOf("/token"), "");
    EXPECT_FALSE(gate.wordOf("/token").isNull());
    EXPECT_EQ(gate.wordOf("/token/frame"), "frame");
    EXPECT_EQ(gate.wordOf("/token/a/b"), "a/b");
    for (const char *other : {"", "/", "//", "/toke", "/tokens", "/Token", "token", "//token", "/x/token", "/token?x", "/%74oken", "/../token"})
        EXPECT_TRUE(gate.wordOf(other).isNull()) << other;
}

TEST(Gate, OnePhone)
{
    Gate gate("token", 0);
    EXPECT_TRUE(gate.admits("192.168.1.30"));
    EXPECT_FALSE(gate.holds(""));
    const QByteArray session = gate.join("192.168.1.30", "", 10);
    EXPECT_EQ(session.size(), 32);
    EXPECT_TRUE(gate.holds(session));
    EXPECT_FALSE(gate.holds("token"));
    // The others are not listened to any more, and the word alone opens nothing.
    EXPECT_FALSE(gate.admits("192.168.1.31"));
    EXPECT_TRUE(gate.join("192.168.1.31", "", 20).isEmpty());
    EXPECT_TRUE(gate.join("192.168.1.30", "guess", 20).isEmpty());
    // The page of the same phone, loaded again.
    EXPECT_EQ(gate.join("192.168.1.30", session, 20), session);
}

TEST(Gate, WhenItIsOver)
{
    Gate late("token", 1000);
    EXPECT_EQ(late.over(1000 + limits::kInviteMs), "");
    EXPECT_EQ(late.over(1001 + limits::kInviteMs), "late");
    EXPECT_TRUE(late.join("a", "", 1001 + limits::kInviteMs).isEmpty());

    Gate gate("token", 0);
    gate.join("a", "", 1000);
    gate.heard(2000, false);
    EXPECT_EQ(gate.over(2000 + limits::kSilentCameraMs), "");
    EXPECT_EQ(gate.over(2001 + limits::kSilentCameraMs), "silent");
    // The phone's own scanner is in front of the page: it takes longer.
    gate.heard(2000, true);
    EXPECT_EQ(gate.over(2001 + limits::kSilentCameraMs), "");
    EXPECT_EQ(gate.over(2001 + limits::kSilentDocumentsMs), "silent");
    gate.heard(limits::kLongestMs, false);
    EXPECT_EQ(gate.over(limits::kLongestMs), "");
    EXPECT_EQ(gate.over(limits::kLongestMs + 1), "long");
}
