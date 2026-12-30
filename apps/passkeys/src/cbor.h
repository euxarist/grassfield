// The little CBOR that CTAP2 speaks (docs/specs/passkeys.md; ADR-0117): a strict reader of the canonical form and a writer. No
// library: the reader refuses everything a browser has no reason to send (floats, tags, null, lengths left open, a number written
// longer than needed, keys out of order or twice, text that is not UTF-8), and it is bounded in depth and in number of items before
// it keeps anything.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace grassfield::passkeys {

using Bytes = std::vector<std::uint8_t>;
using ByteView = std::span<const std::uint8_t>;

namespace cbor {

// CTAP2 nests at most four levels (section 8, "Message Encoding").
inline constexpr int kMaxDepth = 4;
inline constexpr std::size_t kMaxItems = 1024;

class Value
{
public:
    enum class Type { Unsigned, Negative, Bytes, Text, Array, Map, Bool };

    Type type() const { return m_type; }
    bool is(Type type) const { return m_type == type; }

    // Each is meaningful for its own type only.
    std::uint64_t number() const { return m_number; } // Negative: the value is -1 - number()
    bool boolean() const { return m_number != 0; }
    const Bytes &bytes() const { return m_bytes; }
    const std::string &text() const { return m_text; }
    const std::vector<Value> &items() const { return m_items; }
    // A map's keys and values, one after the other.
    std::size_t entries() const { return m_items.size() / 2; }
    const Value &key(std::size_t i) const { return m_items[2 * i]; }
    const Value &value(std::size_t i) const { return m_items[2 * i + 1]; }

    // The value of a key of this map, nullptr when it has none (or when this is no map).
    const Value *find(std::uint64_t key) const;
    const Value *find(std::string_view key) const;
    // -7 and the like.
    bool isNumber(std::int64_t wanted) const;

private:
    friend class Reader;
    Type m_type = Type::Unsigned;
    std::uint64_t m_number = 0;
    Bytes m_bytes;
    std::string m_text;
    std::vector<Value> m_items;
};

// The one item that fills `data` exactly; nothing for anything else.
std::optional<Value> read(ByteView data);

bool validUtf8(std::string_view text);

// Written in the order given: the caller writes the canonical one (the unit tests read every answer back with read()).
class Writer
{
public:
    Writer &map(std::size_t entries) { return head(5, entries); }
    Writer &array(std::size_t items) { return head(4, items); }
    Writer &number(std::int64_t value) { return value >= 0 ? head(0, std::uint64_t(value)) : head(1, std::uint64_t(-1 - value)); }
    Writer &bytes(ByteView value);
    Writer &text(std::string_view value);
    Writer &boolean(bool value);
    const Bytes &data() const { return m_data; }

private:
    Writer &head(std::uint8_t major, std::uint64_t value);
    Bytes m_data;
};

} // namespace cbor
} // namespace grassfield::passkeys
