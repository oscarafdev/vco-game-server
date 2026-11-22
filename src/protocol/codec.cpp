#include "vco/protocol/codec.hpp"
#include <algorithm>
namespace vco::protocol {
Writer &Writer::u8(std::uint8_t v) {
    data.push_back(v);
    return *this;
}
Writer &Writer::u16(std::uint16_t v) {
    return u8(v & 255).u8(v >> 8);
}
Writer &Writer::u32(std::uint32_t v) {
    return u16(v & 65535).u16(v >> 16);
}
Writer &Writer::f32(float v) {
    return u32(std::bit_cast<std::uint32_t>(v));
}
Writer &Writer::raw(std::span<const std::uint8_t> v) {
    data.insert(data.end(), v.begin(), v.end());
    return *this;
}
Writer &Writer::zeros(std::size_t n) {
    data.insert(data.end(), n, 0);
    return *this;
}
Writer &Writer::fixed(const std::string &s, std::size_t n) {
    auto text = latin1(s);
    auto size = std::min(n, text.size());
    raw({reinterpret_cast<const std::uint8_t *>(text.data()), size});
    return zeros(n - size);
}
Writer &Writer::cstring(const std::string &s) {
    auto text = latin1(s);
    raw({reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
    return u8(0);
}
Writer &Writer::short_string(const std::string &s) {
    auto text = latin1(s);
    auto n = std::min<std::size_t>(255, text.size());
    u8(n);
    return raw({reinterpret_cast<const std::uint8_t *>(text.data()), n});
}
Writer &Writer::long_string(const std::string &s) {
    auto text = latin1(s);
    if (text.size() > 65535)
        throw std::length_error("String too long");
    u16(text.size());
    return raw({reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
}
Reader &Reader::seek(std::size_t p) {
    if (p > data.size())
        throw std::out_of_range("Packet seek");
    position = p;
    return *this;
}
std::span<const std::uint8_t> Reader::take(std::size_t n) {
    if (n > data.size() - position)
        throw std::out_of_range("Truncated packet");
    auto result = data.subspan(position, n);
    position += n;
    return result;
}
std::uint8_t Reader::u8() {
    return take(1)[0];
}
std::uint16_t Reader::u16() {
    auto a = take(2);
    return a[0] | (a[1] << 8);
}
std::uint32_t Reader::u32() {
    auto a = take(4);
    return a[0] | (std::uint32_t(a[1]) << 8) | (std::uint32_t(a[2]) << 16) | (std::uint32_t(a[3]) << 24);
}
float Reader::f32() {
    return std::bit_cast<float>(u32());
}
std::string Reader::fixed(std::size_t n) {
    auto a = take(n);
    auto end = std::find(a.begin(), a.end(), 0);
    return utf8(a.first(end - a.begin()));
}
std::string Reader::cstring() {
    auto a = data.subspan(position);
    auto end = std::find(a.begin(), a.end(), 0);
    auto n = static_cast<std::size_t>(end - a.begin());
    position += n + (end != a.end());
    return utf8(a.first(n));
}
std::string latin1(const std::string &s) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        auto c = static_cast<unsigned char>(s[i++]);
        if (c < 128) {
            out += char(c);
            continue;
        }
        std::uint32_t cp = 0;
        int count = 0;
        if ((c & 0xe0) == 0xc0) {
            cp = c & 31;
            count = 1;
        } else if ((c & 0xf0) == 0xe0) {
            cp = c & 15;
            count = 2;
        } else if ((c & 0xf8) == 0xf0) {
            cp = c & 7;
            count = 3;
        } else {
            out += '?';
            continue;
        }
        bool valid = i + count <= s.size();
        for (int j = 0; j < count && i < s.size(); ++j) {
            auto d = static_cast<unsigned char>(s[i++]);
            valid = valid && (d & 0xc0) == 0x80;
            cp = (cp << 6) | (d & 63);
        }
        out += valid && cp < 256 ? char(cp) : '?';
    }
    return out;
}
std::string utf8(std::span<const std::uint8_t> s) {
    std::string out;
    for (auto c : s) {
        if (c < 128)
            out += char(c);
        else {
            out += char(0xc0 | (c >> 6));
            out += char(0x80 | (c & 63));
        }
    }
    return out;
}
Bytes frame(std::span<const std::uint8_t> body) {
    Bytes out;
    out.reserve(body.size() + 8);
    for (auto c : body) {
        out.push_back(c);
        if (c == 0xee)
            out.push_back(0);
    }
    out.push_back(0xee);
    out.push_back(0xee);
    return out;
}
std::vector<Bytes> Deframer::feed(std::span<const std::uint8_t> input) {
    std::vector<Bytes> out;
    for (auto c : input) {
        if (c == 0xee && previous_ == 0xee) {
            if (buffer_.size() > 1) {
                buffer_.pop_back();
                out.push_back(std::move(buffer_));
            }
            buffer_.clear();
            previous_ = 0;
            continue;
        }
        if (!(c == 0 && previous_ == 0xee))
            buffer_.push_back(c);
        previous_ = c;
        if (buffer_.size() > 65536)
            throw std::length_error("Beta message too large");
    }
    return out;
}
} // namespace vco::protocol
