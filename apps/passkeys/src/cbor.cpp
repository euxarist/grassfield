#include "cbor.h"

#include <algorithm>

namespace grassfield::passkeys::cbor {

bool validUtf8(std::string_view text)
{
    const auto byte = [&](std::size_t i) { return static_cast<std::uint8_t>(text[i]); };
    for (std::size_t i = 0; i < text.size();) {
        const std::uint8_t first = byte(i);
        if (first < 0x80) {
            ++i;
            continue;
        }
        const std::size_t length = first >= 0xf0 && first <= 0xf4 ? 4 : first >= 0xe0 && first < 0xf0 ? 3 : first >= 0xc2 && first < 0xe0 ? 2 : 0;
        if (length == 0 || length > text.size() - i)
            return false;
        std::uint32_t point = first & (0x7fu >> length);
        for (std::size_t k = 1; k < length; ++k) {
            if ((byte(i + k) & 0xc0) != 0x80)
                return false;
            point = point << 6 | (byte(i + k) & 0x3fu);
        }
        // Written longer than needed, a surrogate, or past the last character.
        if ((length == 3 && point < 0x800) || (length == 4 && (point < 0x10000 || point > 0x10ffff)) || (point >= 0xd800 && point <= 0xdfff))
            return false;
        i += length;
    }
    return true;
}

class Reader
{
public:
    explicit Reader(ByteView data)
        : m_data(data)
    {
    }

    bool item(Value &out, int depth)
    {
        if (++m_items > kMaxItems || m_at >= m_data.size())
            return false;
        const std::uint8_t first = m_data[m_at++];
        const int major = first >> 5;
        std::uint64_t value = 0;
        if (major == 7) {
            if (first != 0xf4 && first != 0xf5)
                return false;
            out.m_type = Value::Type::Bool;
            out.m_number = first == 0xf5;
            return true;
        }
        if (!argument(first & 0x1f, value))
            return false;
        switch (major) {
        case 0:
        case 1:
            out.m_type = major == 0 ? Value::Type::Unsigned : Value::Type::Negative;
            out.m_number = value;
            return true;
        case 2:
        case 3: {
            if (value > left())
                return false;
            const ByteView raw = m_data.subspan(m_at, std::size_t(value));
            m_at += raw.size();
            if (major == 2) {
                out.m_type = Value::Type::Bytes;
                out.m_bytes.assign(raw.begin(), raw.end());
                return true;
            }
            out.m_type = Value::Type::Text;
            out.m_text.assign(raw.begin(), raw.end());
            return validUtf8(out.m_text);
        }
        case 4:
        case 5: {
            // An item takes a byte at least: a count above what is left is refused before anything is kept for it.
            if (depth >= kMaxDepth || value > left() / (major == 4 ? 1 : 2))
                return false;
            out.m_type = major == 4 ? Value::Type::Array : Value::Type::Map;
            ByteView before;
            for (std::uint64_t i = 0; i < value; ++i) {
                if (major == 5) {
                    const std::size_t start = m_at;
                    if (!item(out.m_items.emplace_back(), depth + 1))
                        return false;
                    const Value::Type type = out.m_items.back().type();
                    if (type != Value::Type::Unsigned && type != Value::Type::Negative && type != Value::Type::Text && type != Value::Type::Bytes)
                        return false;
                    const ByteView key = m_data.subspan(start, m_at - start);
                    if (i > 0 && !comesBefore(before, key))
                        return false;
                    before = key;
                }
                if (!item(out.m_items.emplace_back(), depth + 1))
                    return false;
            }
            return true;
        }
        default:
            return false; // a tag
        }
    }

    bool atEnd() const { return m_at == m_data.size(); }

private:
    std::size_t left() const { return m_data.size() - m_at; }

    bool argument(std::uint8_t low, std::uint64_t &value)
    {
        if (low < 24) {
            value = low;
            return true;
        }
        if (low > 27)
            return false; // reserved, or a length left open
        const std::size_t size = std::size_t(1) << (low - 24);
        if (size > left())
            return false;
        value = 0;
        for (std::size_t i = 0; i < size; ++i)
            value = value << 8 | m_data[m_at++];
        // The shortest form only.
        return low == 24 ? value >= 24 : value >> (4 * size) != 0;
    }

    // CTAP2's order of keys: the type, then the length, then the bytes. Strict, so the same key twice is refused.
    static bool comesBefore(ByteView a, ByteView b)
    {
        if (a[0] >> 5 != b[0] >> 5)
            return a[0] >> 5 < b[0] >> 5;
        if (a.size() != b.size())
            return a.size() < b.size();
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end());
    }

    ByteView m_data;
    std::size_t m_at = 0;
    std::size_t m_items = 0;
};

std::optional<Value> read(ByteView data)
{
    Reader reader(data);
    Value value;
    if (!reader.item(value, 0) || !reader.atEnd())
        return std::nullopt;
    return value;
}

const Value *Value::find(std::uint64_t key) const
{
    if (m_type == Type::Map)
        for (std::size_t i = 0; i < entries(); ++i)
            if (this->key(i).is(Type::Unsigned) && this->key(i).number() == key)
                return &value(i);
    return nullptr;
}

const Value *Value::find(std::string_view key) const
{
    if (m_type == Type::Map)
        for (std::size_t i = 0; i < entries(); ++i)
            if (this->key(i).is(Type::Text) && this->key(i).text() == key)
                return &value(i);
    return nullptr;
}

bool Value::isNumber(std::int64_t wanted) const
{
    return wanted >= 0 ? m_type == Type::Unsigned && m_number == std::uint64_t(wanted) : m_type == Type::Negative && m_number == std::uint64_t(-1 - wanted);
}

Writer &Writer::bytes(ByteView value)
{
    head(2, value.size());
    m_data.insert(m_data.end(), value.begin(), value.end());
    return *this;
}

Writer &Writer::text(std::string_view value)
{
    head(3, value.size());
    m_data.insert(m_data.end(), value.begin(), value.end());
    return *this;
}

Writer &Writer::boolean(bool value)
{
    m_data.push_back(value ? 0xf5 : 0xf4);
    return *this;
}

Writer &Writer::head(std::uint8_t major, std::uint64_t value)
{
    const std::uint8_t top = std::uint8_t(major << 5);
    if (value < 24) {
        m_data.push_back(std::uint8_t(top | value));
        return *this;
    }
    const int size = value <= 0xff ? 1 : value <= 0xffff ? 2 : value <= 0xffffffff ? 4 : 8;
    m_data.push_back(std::uint8_t(top | (size == 1 ? 24 : size == 2 ? 25 : size == 4 ? 26 : 27)));
    for (int shift = 8 * (size - 1); shift >= 0; shift -= 8)
        m_data.push_back(std::uint8_t(value >> shift));
    return *this;
}

} // namespace grassfield::passkeys::cbor
