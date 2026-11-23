#include "vco/game/client_diagnostics.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void report_client_gap(Player &player, const std::string &kind, const std::string &code,
                       const std::string &reason, Json detail) noexcept {
    try {
        detail["Session"] = player.session;
        detail["Account"] = player.account;
        if (player.document.contains("Characters") && player.document.at("Characters").is_array()) {
            const auto &characters = player.document.at("Characters");
            if (player.slot >= 0 && std::size_t(player.slot) < characters.size() && characters[player.slot].is_object())
                detail["Character"] = characters[player.slot].value("Name", std::string{});
        }
        detail["Scene"] = player.scene;
        detail["Npc"] = player.talking;
        detail["Target"] = player.exchange_target;
        if (player.diagnostic_input) {
            const auto &packet = *player.diagnostic_input;
            if (packet.size() >= 2)
                detail["Opcode"] = std::uint16_t(packet[0] | (std::uint16_t(packet[1]) << 8));
            player.data.diagnostics.record(kind, code, reason, std::move(detail), packet);
        } else
            player.data.diagnostics.record(kind, code, reason, std::move(detail));
    } catch (...) {
        // Context collection must not alter packet handling, including incomplete actor setup.
    }
}
} // namespace vco::game
