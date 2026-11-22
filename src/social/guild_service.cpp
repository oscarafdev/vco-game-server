#include "vco/social/guild_service.hpp"
#include "vco/game/data.hpp"
#include "vco/social/guild_projection.hpp"
namespace vco::social {
GuildService::GuildService(std::shared_ptr<State> state, Json contracts, game::ActorHost::Request storage)
    : state_(std::move(state)), storage_(std::move(storage)), contracts_(std::move(contracts)) {
    host_ = std::make_shared<game::ActorHost>(
        "social:guilds", Json{{"Characters", Json::array()}, {"Guilds", Json::array()}}, storage_);
}
GuildService::~GuildService() {
    host_->changed = {};
}
void GuildService::start() {
    auto weak = weak_from_this();
    host_->changed = [weak](const Json &before, const Json &after) {
        if (auto self = weak.lock())
            self->publish(before, after);
    };
    host_->start([weak](Json) {
        if (auto self = weak.lock())
            self->profiles_dirty_ = true;
    });
}
Json GuildService::context(const std::string &session, const Json &input) const {
    auto player = state_->member(session);
    if (!player)
        throw std::runtime_error("Guild sender is no longer online");
    auto result = state_->team_context(session);
    result["Profile"] = player->profile;
    result["Online"] = state_->profiles();
    auto &source = input.at("context");
    result["Founding"] = source.at("Founding");
    result["Money"] = source.at("Money");
    result["HighestSkill"] = source.at("HighestSkill");
    return result;
}
void GuildService::emit(const std::string &session, Json event) {
    if (!closing_ && state_->emit && state_->member(session))
        state_->emit(session, std::move(event));
}
void GuildService::messages(const GuildResult &result) {
    for (auto &message : result.messages) {
        auto sid = state_->by_name(message.at("Name"));
        if (!sid.empty())
            emit(sid, Json{{"packets",
                            Json::array({Json::binary(protocol::system_message(message.at("Text")))})}});
    }
}
void GuildService::publish(const Json &before, const Json &after) {
    auto profiles = state_->profiles();
    for (auto &[name, profile] : profiles.items()) {
        (void)profile;
        auto sid = state_->by_name(name);
        bool joined = joined_.contains(sid);
        if (joined || guild_membership(before, name).guild || guild_membership(after, name).guild)
            emit(sid, guild_projection(after, contracts_, profiles, name, joined ? nullptr : &before));
    }
    joined_.clear();
    if (plan_ && !plan_->published && plan_->document == after) {
        messages(plan_->result);
        plan_->published = true;
    }
}
void GuildService::joined(const std::string &session, bool entering) {
    if (entering)
        joined_.insert(session);
    profiles_dirty_ = true;
}
void GuildService::left() {
    if (host_->ready())
        publish(host_->document(), host_->document());
}
void GuildService::disconnect(const std::string &coordinator) {
    host_->disconnect(coordinator);
}
void GuildService::tick() {
    host_->tick();
    if (closing_ || !host_->ready())
        return;
    plan_.reset(); // Also settles coordinators recovered by timeout or disconnection.
    if (profiles_dirty_) {
        profiles_dirty_ = false;
        auto document = host_->document();
        if (refresh_guild_profiles(document, state_->profiles())) {
            refresh_profiles();
            return;
        }
    }
    if (!joined_.empty())
        publish(host_->document(), host_->document());
}
void GuildService::refresh_profiles() {
    auto self = shared_from_this();
    host_->reserve("social/profile", [self](Json reservation) {
        if (!reservation.value("ok", false)) {
            self->profiles_dirty_ = true;
            return;
        }
        auto document = reservation.at("document");
        if (!refresh_guild_profiles(document, self->state_->profiles())) {
            self->host_->finish("social/profile", reservation.at("owner"), [](Json) {});
            return;
        }
        self->storage_({{"op", "commit"},
                        {"account", reservation.at("account")},
                        {"owner", reservation.at("owner")},
                        {"revision", reservation.at("revision")},
                        {"document", document},
                        {"commandId", game::uuid()},
                        {"kind", "guild-profile"}},
                       [self, owner = reservation.at("owner").get<std::string>()](Json) {
                           self->host_->finish("social/profile", owner,
                                               [self](Json) { self->profiles_dirty_ = true; });
                       });
    });
}
void GuildService::shutdown(game::ActorHost::Reply complete) {
    closing_ = true;
    host_->shutdown(std::move(complete));
}
} // namespace vco::social
