#include "vco/game/data.hpp"
namespace vco::game {
std::string Data::text(const std::string &key, const std::string &fallback,
                       std::vector<std::string> arguments) const {
    auto value = texts.value(key, fallback);
    if (value.empty())
        value = fallback;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        auto token = std::string("{");
        token += std::to_string(i);
        token += '}';
        std::size_t offset = 0;
        while ((offset = value.find(token, offset)) != std::string::npos) {
            value.replace(offset, token.size(), arguments[i]);
            offset += arguments[i].size();
        }
        // Numeric arguments for this original .NET integer format are pre-rounded by callers.
        token.pop_back();
        token += ":0}";
        offset = 0;
        while ((offset = value.find(token, offset)) != std::string::npos) {
            value.replace(offset, token.size(), arguments[i]);
            offset += arguments[i].size();
        }
    }
    return value;
}
} // namespace vco::game
