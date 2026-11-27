#pragma once
#include "vco/common.hpp"
#include <map>

namespace vco::game {
struct BboQuestKey {
    int group = 0, id = 0;
    auto operator<=>(const BboQuestKey &) const = default;
};
struct BboQuestLink {
    std::string action;
    std::vector<std::string> arguments;
    std::string label;
};
struct BboQuestText {
    BboQuestKey key;
    std::string title, description, objective, reward;
    std::vector<BboQuestLink> objective_links, reward_links;
};
// Original client text is evidence, not an executable eligibility/reward rule.
class BboQuestCatalogue {
    std::map<BboQuestKey, BboQuestText> quests_;

  public:
    static BboQuestCatalogue load(const std::filesystem::path &path);
    const BboQuestText *find(BboQuestKey key) const;
    const auto &quests() const {
        return quests_;
    }
};
} // namespace vco::game
