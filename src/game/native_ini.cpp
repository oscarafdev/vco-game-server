#include "vco/game/native_ini.hpp"
#include "vco/game/data.hpp"
#include "vco/protocol/codec.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>

namespace vco::game {
namespace {
std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return value;
}
std::string trim(std::string text) {
    const auto first = text.find_first_not_of(" \r\n\t\v\f"), last = text.find_last_not_of(" \r\n\t\v\f");
    return first == std::string::npos ? "" : text.substr(first, last - first + 1);
}

std::vector<NativeIniSection> binary_ini(const Bytes &bytes) {
    const auto word = [&](std::size_t at) -> std::uint32_t {
        if (at > bytes.size() || bytes.size() - at < 4)
            throw std::runtime_error("Truncated native INI table");
        return protocol::Reader(bytes).seek(at).u32();
    };
    const std::size_t section_bytes = word(10), section_start = 14;
    if (section_bytes > bytes.size() - section_start || section_bytes % 12)
        throw std::runtime_error("Invalid native INI sections");
    const auto key_size_at = section_start + section_bytes;
    const std::size_t key_bytes = word(key_size_at), key_start = key_size_at + 4;
    if (key_bytes > bytes.size() - key_start || key_bytes % 8)
        throw std::runtime_error("Invalid native INI keys");
    const auto pool_size_at = key_start + key_bytes;
    const std::size_t pool_bytes = word(pool_size_at), pool_start = pool_size_at + 4;
    if (pool_bytes > bytes.size() - pool_start)
        throw std::runtime_error("Truncated native INI string pool");
    const auto text = [&](std::uint32_t offset) {
        if (offset & 0x80000000u)
            return std::string{};
        if (offset >= pool_bytes)
            throw std::runtime_error("Native INI string offset outside pool");
        const auto begin = bytes.begin() + pool_start + offset, end = bytes.begin() + pool_start + pool_bytes;
        const auto zero = std::find(begin, end, 0);
        if (zero == end)
            throw std::runtime_error("Unterminated native INI string");
        return protocol::utf8(std::span(&*begin, std::size_t(zero - begin)));
    };
    std::vector<NativeIniSection> sections;
    for (std::size_t at = section_start; at < section_start + section_bytes; at += 12) {
        NativeIniSection section{text(word(at)), {}};
        const std::size_t first = word(at + 4), count = word(at + 8), keys = key_bytes / 8;
        if (first > keys || count > keys - first)
            throw std::runtime_error("Native INI section keys outside table");
        for (std::size_t key = first; key < first + count; ++key) {
            const auto entry = key_start + key * 8;
            section.entries.emplace_back(text(word(entry)), text(word(entry + 4)));
        }
        sections.push_back(std::move(section));
    }
    return sections;
}
} // namespace

std::vector<NativeIniSection> read_native_ini(const std::filesystem::path &path, NativeIniOptions options) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        if (std::filesystem::exists(path))
            throw std::runtime_error("Cannot read native INI: " + path.string());
        return {};
    }
    const Bytes bytes(std::istreambuf_iterator<char>(input), {});
    constexpr std::array<std::uint8_t, 8> magic{0x5a, 4, 1, 4, 3, 7, 7, 7};
    if (bytes.size() >= magic.size() && std::equal(magic.begin(), magic.end(), bytes.begin()))
        return binary_ini(bytes);
    std::istringstream text(std::string(bytes.begin(), bytes.end()));
    std::vector<NativeIniSection> sections{{"", {}}};
    bool first = true;
    for (std::string line; std::getline(text, line);) {
        if (first && line.starts_with("\xef\xbb\xbf"))
            line.erase(0, 3);
        first = false;
        if (options.legacy_text)
            line =
                protocol::utf8(std::span(reinterpret_cast<const std::uint8_t *>(line.data()), line.size()));
        line = trim(line);
        if (line.empty() || line.starts_with(';') || line.starts_with("//"))
            continue;
        if (options.inline_comments) {
            line = trim(line.substr(0, line.find(';')));
            line = trim(line.substr(0, line.find("//")));
        }
        if (line.front() == '[' && line.back() == ']') {
            sections.push_back({trim(line.substr(1, line.size() - 2)), {}});
            continue;
        }
        const auto equal = line.find('=');
        sections.back().entries.emplace_back(trim(line.substr(0, equal)),
                                             equal == std::string::npos ? "" : trim(line.substr(equal + 1)));
    }
    return sections;
}

std::unordered_map<std::string, std::string> ini_header(const std::filesystem::path &path) {
    return ini_section(path, "");
}
std::unordered_map<std::string, std::string> ini_section(const std::filesystem::path &path,
                                                         const std::string &selected) {
    std::unordered_map<std::string, std::string> result;
    const auto name = lower(selected);
    for (const auto &section : read_native_ini(path))
        if (lower(section.name) == name)
            for (const auto &[key, value] : section.entries)
                result[lower(key)] = value;
    return result;
}
} // namespace vco::game
