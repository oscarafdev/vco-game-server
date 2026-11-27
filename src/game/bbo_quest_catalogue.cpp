#include "vco/game/bbo_quest_catalogue.hpp"
#include "vco/game/native_ini.hpp"
#include <charconv>
#include <optional>
#include <set>
#include <sstream>
#include <tuple>

namespace vco::game {
namespace {
std::optional<int> number(std::string_view text) {
    int value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || value <= 0)
        return {};
    return value;
}
struct Section {
    BboQuestKey key;
    char field = 0;
};
std::optional<Section> section(std::string_view name) {
    constexpr std::string_view prefix = "NewTask-";
    if (!name.starts_with(prefix))
        return {};
    name.remove_prefix(prefix.size());
    const auto separator = name.find('-');
    if (separator == std::string_view::npos)
        return {};
    const auto group = number(name.substr(0, separator));
    if (!group || (*group != 1 && *group != 100))
        return {};
    name.remove_prefix(separator + 1);
    const auto suffix = name.find('-');
    const auto id = number(name.substr(0, suffix));
    if (!id)
        return {};
    char field = 0;
    if (suffix != std::string_view::npos) {
        const auto rest = name.substr(suffix + 1);
        if (rest != "T" && rest != "N" && rest != "B")
            return {};
        field = rest.front();
    }
    return Section{{*group, *id}, field};
}
std::vector<BboQuestLink> links(const std::string &text) {
    std::vector<BboQuestLink> result;
    std::size_t at = 0;
    while ((at = text.find("\\L", at)) != std::string::npos) {
        const auto separator = text.find('#', at + 2);
        if (separator == std::string::npos)
            break;
        const auto end = text.find("\\E\\#", separator + 1);
        if (end == std::string::npos)
            break;
        std::istringstream command(text.substr(at + 2, separator - at - 2));
        BboQuestLink link;
        command >> link.action;
        for (std::string word; command >> word;)
            link.arguments.push_back(word);
        link.label = text.substr(separator + 1, end - separator - 1);
        if ((link.action == "AskGoToObj" && link.arguments.size() == 2) ||
            (link.action == "ShowItem" && link.arguments.size() == 1))
            result.push_back(std::move(link));
        at = end + 4;
    }
    return result;
}
} // namespace

BboQuestCatalogue BboQuestCatalogue::load(const std::filesystem::path &path) {
    BboQuestCatalogue result;
    std::set<std::tuple<int, int, char>> seen;
    for (const auto &entry : read_native_ini(path, {.legacy_text = true, .inline_comments = false})) {
        const auto parsed = section(entry.name);
        if (!parsed)
            continue;
        for (const auto &[name, text] : entry.entries) {
            if (name != "name")
                continue;
            auto &[key, title, description, objective, reward, objective_links, reward_links] =
                result.quests_[parsed->key];
            key = parsed->key;
            auto &field = parsed->field == 'T'   ? description
                          : parsed->field == 'N' ? objective
                          : parsed->field == 'B' ? reward
                                                 : title;
            if (!seen.emplace(key.group, key.id, parsed->field).second && field != text)
                throw std::runtime_error("Conflicting original BBO quest text: " + entry.name);
            field = text;
        }
    }
    for (auto &[key, quest] : result.quests_) {
        (void)key;
        quest.objective_links = links(quest.objective);
        quest.reward_links = links(quest.reward);
    }
    return result;
}
const BboQuestText *BboQuestCatalogue::find(BboQuestKey key) const {
    const auto found = quests_.find(key);
    return found == quests_.end() ? nullptr : &found->second;
}
} // namespace vco::game
