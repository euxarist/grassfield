// The CBOR of CTAP2 (apps/passkeys/src/cbor.h): what is read, everything that is refused, and hostile input.
#include "cbor.h"

#include <gtest/gtest.h>

#include <random>

using namespace grassfield::passkeys;
using cbor::Value;

namespace {

Bytes hex(std::string_view text)
{
    Bytes out;
    std::string digits;
    for (const char c : text)
        if (c != ' ')
            digits += c;
    for (std::size_t i = 0; i + 1 < digits.size(); i += 2)
        out.push_back(std::uint8_t(std::stoi(digits.substr(i, 2), nullptr, 16)));
    return out;
}

} // namespace

TEST(Cbor, ReadsEveryKindItKnows)
{
    // {1: h'0102', 2: {"id": "a", "name": "é"}, 3: [true, false, -7], -1: 65536}
    const auto v = cbor::read(hex("a4 01 420102 02 a2 626964 6161 646e616d65 62c3a9 03 83 f5 f4 26 20 1a00010000"));
    ASSERT_TRUE(v);
    EXPECT_EQ(v->find(1)->bytes(), (Bytes{1, 2}));
    EXPECT_EQ(v->find(2)->find("name")->text(), "é");
    ASSERT_EQ(v->find(3)->items().size(), 3u);
    EXPECT_TRUE(v->find(3)->items()[0].boolean());
    EXPECT_FALSE(v->find(3)->items()[1].boolean());
    EXPECT_TRUE(v->find(3)->items()[2].isNumber(-7));
    EXPECT_FALSE(v->find(3)->items()[2].isNumber(6));
    EXPECT_TRUE(v->value(3).isNumber(65536));
    EXPECT_EQ(v->find(4), nullptr);
    EXPECT_EQ(v->find("id"), nullptr);
    EXPECT_EQ(v->find(1)->find("id"), nullptr);
}

TEST(Cbor, RefusesWhatIsNotCanonicalOrNotNeeded)
{
    const std::pair<const char *, const char *> cases[] = {
        {"", "nothing"},
        {"01 01", "two items"},
        {"18 17", "23 in two bytes"},
        {"19 00ff", "255 in three bytes"},
        {"1a 0000ffff", "65535 in five bytes"},
        {"1b 00000000ffffffff", "2^32-1 in nine bytes"},
        {"1c", "a reserved length"},
        {"1f", "an open number"},
        {"5f 41 00 ff", "bytes in pieces"},
        {"7f 61 61 ff", "text in pieces"},
        {"9f ff", "an open list"},
        {"bf ff", "an open map"},
        {"ff", "a stop alone"},
        {"c0 00", "a tag"},
        {"f6", "null"},
        {"f7", "undefined"},
        {"f8 15", "a simple value in two bytes"},
        {"f9 3c00", "a float"},
        {"fb 3ff0000000000000", "a double"},
        {"42 00", "bytes cut short"},
        {"18", "a number cut short"},
        {"82 01", "a list cut short"},
        {"a1 01", "a map without its value"},
        {"5b ffffffffffffffff 00", "a length past the end of everything"},
        {"9b ffffffffffffffff 00", "a count past the end of everything"},
        {"bb 8000000000000000 00", "a map whose size overflows"},
        {"a2 02 00 01 00", "keys out of order"},
        {"a2 01 00 01 00", "the same key twice"},
        {"a2 626262 00 6161 00", "a longer key first"},
        {"a2 6161 00 01 00", "text before numbers"},
        {"a1 80 00", "a list as a key"},
        {"a1 f5 00", "a boolean as a key"},
        {"61 80", "text that is not UTF-8"},
        {"62 c080", "a letter written longer than needed"},
        {"63 eda080", "half a surrogate pair"},
        {"64 f4908080", "past the last character"},
        {"61 c3", "a letter cut in two"},
        {"81 81 81 81 81 00", "five levels"},
    };
    for (const auto &[text, what] : cases)
        EXPECT_FALSE(cbor::read(hex(text))) << what;
    EXPECT_TRUE(cbor::read(hex("81 81 81 81 00"))) << "four levels";
}

TEST(Cbor, StopsAtItsNumberOfItems)
{
    const auto list = [](std::size_t items) {
        cbor::Writer w;
        w.array(items);
        for (std::size_t i = 0; i < items; ++i)
            w.number(0);
        return w.data();
    };
    EXPECT_TRUE(cbor::read(list(cbor::kMaxItems - 1)));
    EXPECT_FALSE(cbor::read(list(cbor::kMaxItems)));
}

TEST(Cbor, WritesWhatItReads)
{
    cbor::Writer w;
    w.map(3).number(1).number(255).number(2).array(4).number(23).number(24).number(256).number(std::int64_t(1) << 40).number(-1).text("x");
    const auto v = cbor::read(w.data());
    ASSERT_TRUE(v);
    EXPECT_TRUE(v->find(1)->isNumber(255));
    EXPECT_TRUE(v->find(2)->items()[3].isNumber(std::int64_t(1) << 40));
    EXPECT_EQ(v->value(2).text(), "x");
}

// Whatever comes in: an answer or a refusal, never a read out of bounds (this runs under the sanitizers too).
TEST(Cbor, HostileInput)
{
    std::mt19937 random(117);
    const Bytes good = hex("a4 01 58200102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20 02 a2 626964 6b6578616d706c652e636f6d "
                           "646e616d65 6161 03 a1 626964 4401020304 04 81 a2 63616c67 26 6474797065 6a7075626c69632d6b6579");
    ASSERT_TRUE(cbor::read(good));
    int read = 0;
    for (int round = 0; round < 200000; ++round) {
        Bytes data;
        if (round % 2) {
            data.resize(random() % 48);
            for (auto &byte : data)
                byte = std::uint8_t(random());
        } else {
            data = good;
            for (unsigned change = random() % 4 + 1; change > 0; --change)
                data[random() % data.size()] = std::uint8_t(random());
            if (random() % 4 == 0)
                data.resize(random() % data.size());
        }
        read += cbor::read(data).has_value();
    }
    EXPECT_GT(read, 0);
}
