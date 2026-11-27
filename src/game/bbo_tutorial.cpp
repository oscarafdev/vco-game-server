#include "vco/game/bbo_tutorial.hpp"
#include "vco/game/client_diagnostics.hpp"
#include "vco/game/player.hpp"
#include "vco/game/prologue_progress.hpp"

namespace vco::game {
bool handle_bbo_tutorial_command(Player &player, const std::vector<std::string> &words) {
    if (words.empty() || words.front() != "NoviceToNext" ||
        protocol::client_variant(player.data.config) != protocol::ClientVariant::BountyBay)
        return false;
    if (words.size() == 2 && words[1] == "All") {
        // Native BBO labels this action "Go to birthplace". Reuse the existing
        // abandon/return path without completing tasks or granting rewards.
        player.skip_prologue();
    } else {
        report_client_gap(player, "command", words.front(),
                          words.size() == 1 ? "unsupported_tutorial_chapter_skip" : "invalid_arguments");
        player.show_bbo_tutorial();
    }
    return true;
}

bool Player::show_bbo_tutorial() {
    if (protocol::client_variant(data.config) != protocol::ClientVariant::BountyBay)
        return false;
    // The client renders its own newplayertask.ini text, including formatting.
    // Pages follow durable gameplay progress. Displaying an instruction cannot
    // grant rewards or complete the captain/crew/shipyard's dialogue requirements.
    if (const auto page = prologue_guide_page(character()["Prologue"]))
        send(protocol::script("NewTask " + std::to_string(*page)));
    return true;
}
} // namespace vco::game
