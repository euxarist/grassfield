// Sticky Keys (ADR-0097, docs/specs/compositor.md FR61): the option found among the keyboard's, and what the menu bar is told.
#include "core/StickyKeys.hpp"

#include <gtest/gtest.h>

using namespace gf::sticky;

TEST(StickyKeys, TheOptionAmongTheOthers) {
    EXPECT_TRUE(chosen("grassfield:sticky_keys"));
    EXPECT_TRUE(chosen("compose:caps,grassfield:sticky_keys"));
    EXPECT_TRUE(chosen("compose:caps, grassfield:sticky_keys ,grp:alts_toggle"));
    EXPECT_FALSE(chosen(""));
    EXPECT_FALSE(chosen(","));
    EXPECT_FALSE(chosen("compose:caps,grassfield:sticky_keys_x"));
}

TEST(StickyKeys, OnlyTheModifierKeysAndEachOnce) {
    EXPECT_EQ(held(0, 0), Held{});
    EXPECT_EQ(held(0x02U | 0x10U, 0x02U | 0x10U), Held{}) << "Caps Lock and Num Lock have their own lights";
    EXPECT_EQ(held(0x01U | 0x40U, 0), (Held{.latched = 0x41U, .locked = 0}));
    EXPECT_EQ(held(0x01U, 0x01U | 0x02U), (Held{.latched = 0, .locked = 0x01U})) << "a locked key is not said twice";
}

TEST(StickyKeys, TheEvent) {
    EXPECT_EQ(heldJson(held(0, 0)), R"({"v":"gfc/1","type":"keys-held","latched":[],"locked":[]})");
    EXPECT_EQ(heldJson(held(0x01U, 0x04U)), R"({"v":"gfc/1","type":"keys-held","latched":["shift"],"locked":["ctrl"]})");
    EXPECT_EQ(heldJson(held(0x80U | 0x40U | 0x08U, 0)), R"({"v":"gfc/1","type":"keys-held","latched":["alt","super","altgr"],"locked":[]})");
}
