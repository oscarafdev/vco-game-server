#pragma once
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace vco::game {
inline std::optional<int> integer_argument(std::string_view text) {
    if (!text.empty() && text.front() == '+')
        text.remove_prefix(1);
    if (text.empty())
        return {};
    int value = 0;
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        return {};
    return value;
}
inline std::optional<std::vector<int>> integer_arguments(const std::vector<std::string> &words,
                                                         std::size_t count) {
    if (words.size() != count + 1)
        return {};
    std::vector<int> values;
    for (std::size_t i = 1; i < words.size(); ++i) {
        auto value = integer_argument(words[i]);
        if (!value)
            return {};
        values.push_back(*value);
    }
    return values;
}
} // namespace vco::game
