#pragma once
#include "vco/common.hpp"
#include <bit>
#include <span>
namespace vco::protocol {
struct Writer {
    Bytes data;
    Writer() = default;
    explicit Writer(std::uint16_t id) {
        u16(id);
    }
    Writer &u8(std::uint8_t value);
    Writer &u16(std::uint16_t value);
    Writer &u32(std::uint32_t value);
    Writer &f32(float value);
    Writer &raw(std::span<const std::uint8_t> value);
    Writer &zeros(std::size_t size);
    Writer &fixed(const std::string &utf8, std::size_t size);
    Writer &cstring(const std::string &utf8);
    Writer &short_string(const std::string &utf8);
    Writer &long_string(const std::string &utf8);
};
struct Reader {
    std::span<const std::uint8_t> data;
    std::size_t position = 0;
    explicit Reader(std::span<const std::uint8_t> input) : data(input) {}
    Reader &seek(std::size_t offset);
    std::uint8_t u8();
    std::uint16_t u16();
    std::uint32_t u32();
    float f32();
    std::span<const std::uint8_t> take(std::size_t size);
    std::string fixed(std::size_t size);
    std::string cstring();
};
std::string latin1(const std::string &utf8);
std::string utf8(std::span<const std::uint8_t> latin);
Bytes frame(std::span<const std::uint8_t> body);
class Deframer {
    Bytes buffer_;
    std::uint8_t previous_ = 0;

  public:
    std::vector<Bytes> feed(std::span<const std::uint8_t> data);
};
} // namespace vco::protocol
