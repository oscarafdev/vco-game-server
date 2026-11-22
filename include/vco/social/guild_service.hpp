#pragma once
#include "vco/game/actor_host.hpp"
#include "vco/social/guild_engine.hpp"
#include "vco/social/state.hpp"
#include <set>
namespace vco::social {
// Administrative plans stay in the social process. A zone may commit a reserved plan
// with its player's wallet, and only the recovered durable social document is published.
class GuildService : public std::enable_shared_from_this<GuildService> {
    std::shared_ptr<State> state_;
    std::shared_ptr<game::ActorHost> host_;
    game::ActorHost::Request storage_;
    Json contracts_;
    struct Plan {
        std::string coordinator, owner;
        Json document;
        GuildResult result;
        bool published = false;
    };
    std::optional<Plan> plan_;
    std::set<std::string> joined_;
    bool profiles_dirty_ = false, closing_ = false;
    Json context(const std::string &session, const Json &input) const;
    void emit(const std::string &session, Json event);
    void messages(const GuildResult &result);
    void publish(const Json &before, const Json &after);
    void refresh_profiles();
    void command(const std::string &session, const Json &input, const std::string &coordinator,
                 game::ActorHost::Reply reply);
    void option(const std::string &session, const Json &input, game::ActorHost::Reply reply);
    void chat(const std::string &session, const std::vector<std::string> &words);

  public:
    GuildService(std::shared_ptr<State> state, Json contracts, game::ActorHost::Request storage);
    ~GuildService();
    void start();
    void joined(const std::string &session, bool entering = true);
    void left();
    void disconnect(const std::string &coordinator);
    bool can_handoff() const {
        return !closing_ && host_->ready();
    }
    bool handle(const std::string &session, const Json &input, const std::string &coordinator,
                game::ActorHost::Reply reply);
    void tick();
    void shutdown(game::ActorHost::Reply complete);
};
} // namespace vco::social
