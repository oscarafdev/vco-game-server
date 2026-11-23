#include "vco/game/guild_commit.hpp"
#include "vco/game/client_diagnostics.hpp"
#include "zone.hpp"
namespace vco::services::detail {
void Zone::bind_player(const std::shared_ptr<game::Player> &p) {
    const auto sid = p->session;
    p->transfer_scene = [this, weak = std::weak_ptr<game::Player>(p)](int scene, game::Vec3 at) {
        auto player = weak.lock();
        return player ? request_transfer(player, scene, at) : true;
    };
    p->transact = [this](game::ActorOperation operation) {
        return !draining && transactions.enqueue(std::move(operation));
    };
    p->resolve_characters = [directory = directory](auto names, auto complete) {
        directory->resolve(std::move(names), std::move(complete));
    };
    p->chat = [this, sid](const std::string &text, int channel) {
        social->request({{"op", "chat"}, {"session", sid}, {"text", text}, {"channel", channel}},
                        [](Json) {});
    };
    p->social_action = [this, sid](auto words) {
        const auto command = words.empty() ? std::string("unknown") : words.front();
        social->request({{"op", "command"}, {"session", sid}, {"words", std::move(words)}},
                        [this, sid, command](Json result) {
                            auto found = actors.find(sid);
                            if (found != actors.end() && !result.value("ok", false)) {
                                game::report_client_gap(*found->second.player, "command", command,
                                                        "downstream_rejected");
                                found->second.player->send(
                                    protocol::system_message("The social command could not be completed."));
                            }
                        });
    };
    p->guild_action = [target = social, weak = std::weak_ptr<game::Player>(p)](Json command) {
        auto p = weak.lock();
        if (!p || p->leaving || !p->fault.empty())
            return;
        command["session"] = p->session;
        target->request(std::move(command), [target, p](Json result) {
            if (!result.value("ok", false)) {
                if (!p->leaving)
                    p->send(protocol::system_message("The guild service is busy. Try again."));
                return;
            }
            if (result.contains("actor"))
                game::commit_guild_plan(
                    p, result, [target, sid = p->session](const std::string &owner, auto complete) {
                        target->request({{"op", "guild-finish"}, {"session", sid}, {"owner", owner}},
                                        std::move(complete));
                    });
        });
    };
    p->scene_changed = [this, sid](int) {
        auto found = actors.find(sid);
        if (found != actors.end())
            refresh_social(found->second.player, true);
    };
}
} // namespace vco::services::detail
