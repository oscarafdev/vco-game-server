#include "vco/game/native_dialogue_resources.hpp"
#include "vco/game/data.hpp"
#include "vco/game/native_ini.hpp"
#include <charconv>
#include <map>
#include <set>
namespace vco::game {
namespace {
const std::string &numeric_key(const std::string &key) {
    auto begin = key.data(), end = begin + key.size();
    if (begin != end && *begin == '+') {
        ++begin;
        if (begin == end || *begin < '0' || *begin > '9')
            throw std::runtime_error("Native dialogue key must be a signed decimal identifier");
    }
    int value = 0;
    auto result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end)
        throw std::runtime_error("Native dialogue key must be a signed decimal identifier");
    return key;
}
} // namespace
Json native_dialogue_text(const std::string &key) {
    return Json::array({5, 0, numeric_key(key)});
}
Json native_dialogue_option(int command, const std::string &key) {
    return Json::array({6, command, numeric_key(key)});
}
void validate_dialogue_resources(const Json &npcs, const std::filesystem::path &resource) {
    std::map<std::string, std::set<std::string>> profiles;
    for (auto &npc : npcs) {
        std::vector<std::string> keys;
        for (auto &option : npc.at("Options")) {
            auto key = option.value("ResourceKey", std::string{});
            if (!key.empty())
                keys.push_back(key);
        }
        auto greeting = npc.value("GreetingResourceKey", std::string{});
        if (!greeting.empty())
            keys.push_back(greeting);
        auto profile = npc.value("ChatSet", std::string{});
        if (profile.empty()) {
            if (!keys.empty())
                throw std::runtime_error("Resource dialogue requires ChatSet");
            continue;
        }
        if (profile.size() > 255 || std::any_of(profile.begin(), profile.end(), [](unsigned char c) {
                return !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
                       c != '_' && c != '-';
            }))
            throw std::runtime_error("ChatSet must be a resource basename without extension");
        auto folded = profile;
        for (char &c : folded)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        if (!profiles.contains(folded)) {
            const auto path = resolve_case(resource, "ini/window/npc_menu/" + profile + ".ini");
            if (!std::filesystem::exists(path))
                throw std::runtime_error("Missing native dialogue profile: " + profile);
            auto &available = profiles[folded];
            for (const auto &section : read_native_ini(path))
                for (const auto &[key, value] : section.entries)
                    if (!key.empty() && !value.empty())
                        available.insert(key);
        }
        for (auto &key : keys)
            if (!profiles.at(folded).contains(numeric_key(key)))
                throw std::runtime_error("Native dialogue key is absent from profile: " + profile + "/" +
                                         key);
    }
}
} // namespace vco::game
