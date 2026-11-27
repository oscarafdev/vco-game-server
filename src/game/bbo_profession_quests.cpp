#include "vco/game/bbo_profession_quests.hpp"
#include "vco/game/bbo_character_level.hpp"
#include "vco/game/bbo_quest_catalogue.hpp"
#include "vco/game/client_diagnostics.hpp"
#include "vco/game/player.hpp"
#include <charconv>
#include <limits>

namespace vco::game {
namespace {
bool bbo(const Data &data) {
    return protocol::client_variant(data.config) == protocol::ClientVariant::BountyBay;
}
std::optional<int> integer(const Json &value, int maximum) {
    if (!value.is_number_integer() || value < 1 || value > maximum)
        return {};
    return value.get<int>();
}
} // namespace

int bbo_profession(const Json &character) {
    const auto value = character.find("WorkType");
    return value == character.end() ? 0 : integer(*value, 5).value_or(0);
}
bool bbo_native_quest(const Data &data, const Json &progress) {
    return bbo(data) && progress.is_object() && progress.contains("Group");
}
std::optional<std::uint32_t> bbo_accepted_quest_state(const Data &data, const Json &progress) {
    // UILogic_Main 0x1020fb90 decodes decimal State: 1 | 25 | 00 | 0 | group.
    if (!bbo_native_quest(data, progress))
        return 1;
    if (!progress.contains("Id") || !integer(progress.at("Id"), std::numeric_limits<int>::max()))
        return {};
    const auto group = integer(progress.at("Group"), 9999);
    return group ? std::optional<std::uint32_t>(1250000000u + *group) : std::nullopt;
}
void project_bbo_profession(Player &player) {
    if (bbo(player.data))
        player.properties["WorkType"] = bbo_profession(player.character());
}
void refresh_bbo_profession_objectives(Player &player, bool tutor_skill_learned) {
    if (!bbo(player.data))
        return;
    const auto instructor = player.data.npc(player.talking);
    for (auto &progress : player.character().at("Quests")) {
        if (!bbo_native_quest(player.data, progress) || !progress.contains("Id") ||
            !integer(progress.at("Group"), 9999) ||
            !integer(progress.at("Id"), std::numeric_limits<int>::max()) || !player.data.bbo_quests ||
            !player.data.bbo_quests->find({progress.at("Group"), progress.at("Id")}))
            continue;
        for (const auto &contract : player.data.bbo_profession_quests) {
            if (contract.at("Group") != progress.at("Group") || contract.at("Id") != progress.at("Id"))
                continue;
            const auto objective = contract.at("Objective").get<std::string>();
            const bool achieved = objective == "SelectProfession"
                                      ? bbo_profession(player.character()) != 0
                                      : objective == "LearnTutorSkill" && tutor_skill_learned && instructor &&
                                            instructor->at("Scene") == contract.at("TutorScene") &&
                                            instructor->at("Id") == contract.at("TutorId");
            if (achieved && progress.value("Count", 0) != 1) {
                progress["Count"] = 1;
                player.dirty = true;
            }
        }
    }
}
bool handle_bbo_profession_command(Player &player, const std::vector<std::string> &words) {
    if (words.empty() || (words.front() != "SelectWork" && words.front() != "NewTaskOk") || !bbo(player.data))
        return false;
    if (words.front() == "NewTaskOk") {
        int id = 0;
        bool valid = words.size() == 3 && words[1] == "0";
        if (valid) {
            const auto &argument = words[2];
            const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), id);
            valid = parsed.ec == std::errc{} && parsed.ptr == argument.data() + argument.size() && id > 0;
        }
        if (!valid) {
            report_client_gap(player, "command", words.front(), "invalid_arguments");
            return true;
        }
        Json pending = Json::array();
        for (const auto &contract : player.data.bbo_profession_quests)
            if (contract.at("Id") == id)
                pending.push_back({{"Group", contract.at("Group")}, {"Pending", contract.at("Pending")}});
        report_client_gap(player, "command", words.front(),
                          pending.empty() ? "unimplemented_bbo_quest" : "original_quest_contract_incomplete",
                          {{"QuestId", id}, {"Contracts", pending}});
        return true;
    }
    int profession = 0;
    if (words.size() == 2) {
        const auto &argument = words[1];
        const auto result = std::from_chars(argument.data(), argument.data() + argument.size(), profession);
        if (result.ec != std::errc{} || result.ptr != argument.data() + argument.size())
            profession = 0;
    }
    if (words.size() != 2 || profession < 1 || profession > 5) {
        report_client_gap(player, "command", words.front(), "invalid_arguments");
        return true;
    }
    const auto current = bbo_profession(player.character());
    const auto stored = player.character().find("WorkType");
    if (stored != player.character().end() &&
        (!stored->is_number_integer() || (*stored != 0 && current == 0))) {
        report_client_gap(player, "command", words.front(), "invalid_saved_profession");
        return true;
    }
    if (current != 0 && current != profession) {
        report_client_gap(player, "command", words.front(), "unsupported_profession_change");
        return true;
    }
    if (current == 0) {
        player.character()["WorkType"] = profession;
        player.dirty = true;
    }
    player.set("WorkType", profession);
    project_bbo_character_level(player);
    refresh_bbo_profession_objectives(player);
    return true;
}
} // namespace vco::game
