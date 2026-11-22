#include "vco/game/search_areas.hpp"
#include <charconv>
#include <cmath>
namespace vco::game {
namespace {
std::string trim(const std::string &text) {
    auto first = text.find_first_not_of(" \r\n\t\v\f"), last = text.find_last_not_of(" \r\n\t\v\f");
    return first == std::string::npos ? std::string{} : text.substr(first, last - first + 1);
}
float number(std::string text) {
    text = trim(text);
    auto first = text.data(), last = first + text.size();
    if (first != last && *first == '+') {
        ++first;
        if (first == last || *first == '-')
            throw std::runtime_error("Invalid PATH search area");
    }
    float value = 0;
    auto result = std::from_chars(first, last, value);
    if (result.ec != std::errc{} || result.ptr != last || !std::isfinite(value))
        throw std::runtime_error("Invalid or nonfinite PATH search area");
    return value;
}
} // namespace
std::vector<SearchArea> load_search_areas(const std::filesystem::path &path, int scene) {
    std::ifstream input(path);
    std::vector<SearchArea> areas;
    bool selected = false, first_line = true;
    if (!input) {
        if (std::filesystem::exists(path))
            throw std::runtime_error("Cannot read PATH search areas");
        return areas;
    }
    std::string section = "[";
    section += std::to_string(scene);
    section += ']';
    for (std::string line; std::getline(input, line);) {
        if (first_line && line.starts_with("\xef\xbb\xbf"))
            line.erase(0, 3);
        first_line = false;
        line = trim(line.substr(0, line.find(';')));
        if (line.starts_with('[')) {
            selected = line == section;
            continue;
        }
        if (!selected)
            continue;
        auto equals = line.find('=');
        if (equals == std::string::npos)
            continue;
        auto key = trim(line.substr(0, equals));
        for (char &c : key)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        if (!key.starts_with("area"))
            continue;
        std::array<float, 4> values{};
        auto text = line.substr(equals + 1);
        std::size_t offset = 0;
        for (std::size_t i = 0; i < values.size(); ++i) {
            auto comma = text.find(',', offset);
            if ((i + 1 < values.size()) != (comma != std::string::npos))
                throw std::runtime_error("Invalid PATH search area field count");
            values[i] = number(text.substr(offset, comma == std::string::npos ? comma : comma - offset));
            if (comma != std::string::npos)
                offset = comma + 1;
        }
        areas.push_back({values[0], values[1], values[2], values[3]});
    }
    return areas;
}
} // namespace vco::game
