#include "vco/game/native_movement.hpp"
#include "vco/game/client_diagnostics.hpp"
#include "vco/game/client_control.hpp"
#include "vco/game/bbo_tutorial.hpp"
#include "vco/game/bbo_character_level.hpp"
#include "vco/game/quest_tracking.hpp"
#include "vco/game/bbo_profession_quests.hpp"
#include "vco/game/player.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
namespace {
struct InputObservation {
    const Bytes *&slot;
    const Bytes *previous;
    InputObservation(const Bytes *&target, const Bytes &packet) : slot(target), previous(target) {
        slot = &packet;
    }
    ~InputObservation() { slot = previous; }
};
} // namespace
void Player::handle(const Bytes &packet) {
    const InputObservation observation(diagnostic_input, packet);
    try {
        protocol::Reader reader(packet);
        auto id = reader.u16();
        if (id == 8) {
            if (!stall.open)
                interact(reader.seek(0x16).u32());
            return;
        }
        if (id == 9) {
            int target = reader.u32();
            reader.u32();
            int option = reader.u16();
            choose_option(target, option);
            return;
        }
        if (id == 15) {
            tutorial_scene_loaded();
            project_bbo_character_level(*this, BboLevelProjection::scene_ready);
            claim_loot();
            return;
        }
        if (id == 0x12) {
            float x = reader.f32(), z = reader.f32();
            if (std::isfinite(x) && std::isfinite(z))
                move_to({{x, z}});
            else
                report_client_gap(*this, "packet", std::to_string(id), "invalid_coordinates");
            return;
        }
        if (id == 0x0b || id == 0x10) {
            exchange_target = id == 0x10 ? reader.seek(0x16).u32() : 0;
            std::size_t offset = id == 0x10 ? 0x1e : 2;
            if (packet.size() > offset && packet[offset] == '#') {
                if (auto points = read_native_movement(std::span(packet).subspan(offset)))
                    move_to(*points);
                else
                    report_client_gap(*this, "packet", std::to_string(id), "invalid_movement");
                return;
            }
            auto text = reader.seek(id == 0x10 ? 0x1e : 2).cstring();
            std::istringstream input(text);
            std::vector<std::string> words;
            for (std::string word; input >> word;)
                words.push_back(word);
            if (!words.empty()) {
                if (handle_client_control(*this, words))
                    return;
                if (handle_bbo_profession_command(*this, words))
                    return;
                if (handle_quest_tracking_command(*this, words))
                    return;
                const bool known = std::any_of(data.known_commands.begin(), data.known_commands.end(),
                    [&](const Json &entry) { return entry.get_ref<const std::string &>() == words.front(); });
                if (id == 0x0b && !known && !text.starts_with('/')) {
                    if (data.config.value("ProtocolDiagnostics", Json::object()).value("CaptureAmbiguousText", true))
                        report_client_gap(*this, "text", words[0], "routed_as_chat", {{"Text", text}});
                    if (chat)
                        chat(text, 0);
                } else
                    command(words);
            }
            return;
        }
        report_client_gap(*this, "packet", std::to_string(id), "unhandled");
    } catch (const std::exception &) {
        report_client_gap(*this, "packet", packet.size() >= 2 ? std::to_string(packet[0] | (packet[1] << 8)) : "short",
                          "processing_error");
        throw;
    }
}
void Player::command(const std::vector<std::string> &words) {
    if (handle_bbo_profession_command(*this, words))
        return;
    if (handle_quest_tracking_command(*this, words))
        return;
    auto &name = words[0];
    if (name == "/tutorial") {
        show_tutorial();
        return;
    }
    if (debug_command(words))
        return;
    if (trade_command(words))
        return;
    if (stall_command(words))
        return;
    if (mail_command(words))
        return;
    if (social_command(words))
        return;
    if (guild_command(words))
        return;
    if (directed_item_command(words))
        return;
    if (name == "ChangePetName" && words.size() >= 2) {
        rename_pet(words[1]);
        return;
    }
    if (name == "PetCmd" && words.size() >= 2) {
        command_pet(words[1]);
        return;
    }
    if (name == "PetSkill" && words.size() >= 2) {
        report_client_gap(*this, "command", name, "unimplemented", {{"Arguments", words}});
        send(protocol::system_message("Your pet has not learned any skills."));
        return;
    }
    if (name == "/cmd" && words.size() >= 2) {
        auto first = words.begin();
        while (first != words.end() && *first == "/cmd")
            ++first;
        if (first != words.end())
            command(std::vector<std::string>(first, words.end()));
        return;
    }
    if (name == "/talk" && words.size() == 2) {
        interact(std::stoi(words[1]));
        return;
    }
    if (name == "/opt" && words.size() >= 2) {
        choose_option(words.size() > 2 ? std::stoi(words[2]) : talking, std::stoi(words[1]));
        return;
    }
    if (action_command(words))
        return;
    if (fleet_command(words) || ship_service_command(words))
        return;
    if (name == "UseUniqueSkill" && (words.size() == 2 || words.size() == 4)) {
        use_unique_skill(std::stoi(words[1]), words.size() > 2 ? std::stoi(words[2]) : 0,
                         words.size() > 3 ? std::stoi(words[3]) : 0);
        return;
    }
    if (name == "NextAmmo" && words.size() == 3 && (words[1] == "L" || words[1] == "R")) {
        select_ammunition(std::stoi(words[2]), words[1] == "L" ? 0 : 1);
        return;
    }
    if (name == "LeaveGroup") {
        if (!leave_prologue_battle() && !leave_coast()) {
            refresh_exit(true);
            send(protocol::system_message("There is nothing to leave here."));
        }
        return;
    }
    if (name == "/sail" || name == "/land") {
        sail_off();
        return;
    }
    if (handle_bbo_tutorial_command(*this, words))
        return;
    if (name == "NoviceToNext" && words.size() == 2 && words[1] == "All") {
        if (scene == data.prologue["HighSeasScene"] && !character()["Prologue"].is_null() &&
            character()["Prologue"]["Step"] == "HighSeas" &&
            std::any_of(character()["Quests"].begin(), character()["Quests"].end(),
                        [&](const Json &quest) { return quest["Id"] == data.prologue["LetterQuest"]; })) {
            for (auto &link : data.links["Links"])
                if (link["Id"] == 91702)
                    use_link(link);
        } else
            show_tutorial();
        return;
    }
    if (name == "NoviceToNext") {
        show_tutorial();
        return;
    }
    if (name == "ShowRewardInfo") {
        for (auto &quest : data.quests)
            if (quest["Id"] == data.tutorial_rules["ReportQuestId"])
                send(protocol::system_message(
                    data.text("tutorial.reward",
                              "The Docker's report pays {0} silver and {1} experience on delivery. The guide "
                              "grants no separate reward.",
                              {std::to_string(quest["Gold"].get<int>()),
                               std::to_string(quest["Experience"].get<int>())})));
        return;
    }
    if (name == "Skill" && words.size() == 3) {
        tutor(std::stoi(words[1]), words[2]);
        return;
    }
    if ((name == "QMI" || name == "MakingItem") && words.size() <= 2) {
        std::string item = words.size() == 2 ? words[1] : "";
        if (name == "QMI")
            query_recipe(item);
        else if (!item.empty())
            craft(item);
        return;
    }
    if (name == "Search" || name == "/gather" || name == "/recolectar") {
        search_resources();
        return;
    }
    if (name == "/loot") {
        claim_loot();
        return;
    }
    if ((name == "SeeRw_ListNum" || name == "SeeMemoryNum") && words.size() <= 2) {
        set(name, words.size() == 2 ? std::stoi(words[1]) : 0);
        return;
    }
    if (inventory_command(words))
        return;
    if (name == "SetVisitedSea" && words.size() == 1) {
        visit_ocean();
        return;
    }
    if (name == "Stop" || name == "StopMove") {
        cancel_interaction();
        stop();
        return;
    }
    if (name == "AskLogout") {
        checkpoint();
        logout_at = Clock::now() + std::chrono::seconds(5);
        send(protocol::script("LogoutTimer 5"));
        return;
    }
    if (name == "CancelLogout") {
        logout_at = Clock::time_point::max();
        send(protocol::script("LogoutCancel"));
        return;
    }
    report_client_gap(*this, "command", name, "unhandled", {{"Arguments", words}});
}
} // namespace vco::game
