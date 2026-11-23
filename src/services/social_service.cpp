#include "vco/game/data.hpp"
#include "vco/diagnostics/protocol_gaps.hpp"
#include "vco/services/services.hpp"
#include "vco/social/guild_service.hpp"
#include "vco/social/session_handoffs.hpp"
#include "vco/social/state.hpp"
namespace vco::services {
namespace {
struct Social : Service {
    diagnostics::ProtocolGaps diagnostics;
    runtime::RpcServer server;
    protocol::Packets packets{"data"};
    std::shared_ptr<vco::social::State> state =
        std::make_shared<vco::social::State>(packets, read_json("data/contracts/social.json"));
    std::shared_ptr<runtime::RpcClient> storage;
    std::shared_ptr<vco::social::GuildService> guilds;
    asio::steady_timer timer;
    std::map<std::string, std::weak_ptr<runtime::Peer>> peers;
    std::map<runtime::Peer *, std::string> coordinators;
    vco::social::SessionHandoffs handoffs;
    std::map<std::string, std::deque<Json>> deferred_events;
    bool closing = false, drained = false;
    void flush_events(const std::string &sid) {
        auto held = deferred_events.find(sid);
        if (held == deferred_events.end())
            return;
        auto events = std::move(held->second);
        deferred_events.erase(held);
        auto owner = peers.find(sid);
        if (owner != peers.end())
            if (auto peer = owner->second.lock())
                for (auto &event : events)
                    peer->send({{"session", sid}, {"social", std::move(event)}});
    }
    void deliver(const std::string &sid, Json event) {
        auto found = peers.find(sid);
        if (found == peers.end())
            return;
        auto peer = found->second.lock();
        if (!peer)
            return;
        auto owner = coordinators.find(peer.get());
        if (owner != coordinators.end() && handoffs.pending(sid, owner->second)) {
            auto &queue = deferred_events[sid];
            if (queue.size() >= 256)
                peer->send({{"session", sid}, {"disconnect", true}});
            else
                queue.push_back(std::move(event));
            return;
        }
        flush_events(sid);
        peer->send({{"session", sid}, {"social", std::move(event)}});
    }
    const std::string &coordinator(const std::shared_ptr<runtime::Peer> &peer) {
        auto [connection, created] = coordinators.try_emplace(peer.get(), "zone/" + game::uuid());
        if (created) {
            auto weak = std::weak_ptr<runtime::Peer>(peer);
            peer->disconnected = [this, weak, owner = connection->second] {
                auto disconnected = weak.lock();
                std::vector<std::string> gone;
                for (auto &[sid, target] : peers)
                    if (target.lock() == disconnected)
                        gone.push_back(sid);
                for (auto &sid : gone) {
                    handoffs.cancel(sid, owner);
                    deferred_events.erase(sid);
                    state->leave(sid);
                    peers.erase(sid);
                }
                guilds->disconnect(owner);
                guilds->left();
                if (disconnected)
                    coordinators.erase(disconnected.get());
            };
        }
        return connection->second;
    }
    ~Social() override {
        timer.cancel();
        state->emit = {};
        server.close();
    }
    Social(asio::io_context &io, const Json &config)
        : diagnostics(config, "social"), server(io, config["Endpoints"]["social"][1]),
          storage(runtime::connect_service(io, config, "storage")), timer(io) {
        state->emit = [this](const std::string &sid, Json event) { deliver(sid, std::move(event)); };
        guilds = std::make_shared<vco::social::GuildService>(
            state, read_json("data/contracts/guild.json"), [target = storage](Json command, auto reply) {
                target->request(std::move(command), std::move(reply));
            });
        guilds->start();
        server.handler = [this](Json command, runtime::Reply reply, std::shared_ptr<runtime::Peer> peer) {
            std::string op = command.at("op"), sid = command.at("session");
            if (closing) {
                reply({{"ok", false}, {"error", "Social service is draining"}});
                return;
            }
            if (op == "locate-account") {
                auto profiles = state->profiles();
                for (auto &[name, profile] : profiles.items()) {
                    (void)name;
                    if (profile.value("Account", std::string{}) == command.at("account") &&
                        profile.contains("Zone")) {
                        reply({{"ok", true}, {"found", true}, {"zone", profile.at("Zone")}});
                        return;
                    }
                }
                reply({{"ok", true}, {"found", false}});
                return;
            }
            if (op == "accept-handoff") {
                auto current = peers.find(sid);
                auto source = current == peers.end() ? nullptr : current->second.lock();
                auto owner = source ? coordinators.find(source.get()) : coordinators.end();
                if (!source || source == peer || !state->member(sid) || owner == coordinators.end() ||
                    !handoffs.accept(sid, command.value("ticket", std::string{}), owner->second)) {
                    reply({{"ok", false}, {"error", "Invalid or expired social handoff"}});
                    return;
                }
                coordinator(peer);
                peers[sid] = peer;
                flush_events(sid);
                // A replacement world actor starts with empty local team properties.
                // Replay the existing state without leaving/recreating the team.
                state->join(sid, state->member(sid)->profile, true);
                reply({{"ok", true}});
                return;
            }
            if (op == "join") {
                auto existing = peers.find(sid);
                if (existing != peers.end() && existing->second.lock() != peer) {
                    reply({{"ok", false}, {"error", "Social session belongs to another zone"}});
                    return;
                }
                coordinator(peer);
                peers[sid] = peer;
                bool entering = state->member(sid) == nullptr;
                state->join(sid, command.at("profile"));
                guilds->joined(sid, entering);
                reply(Json{{"ok", true}});
                return;
            }
            auto connection = coordinators.find(peer.get());
            if (op == "guild-finish" && connection != coordinators.end()) {
                guilds->handle(sid, command, connection->second, std::move(reply));
                return;
            }
            auto owner = peers.find(sid);
            if (owner == peers.end() || owner->second.lock() != peer) {
                reply(Json{{"ok", op == "leave"}});
                return;
            }
            if (op == "prepare-handoff") {
                if (!guilds->can_handoff() || connection == coordinators.end()) {
                    reply({{"ok", false}, {"error", "Social account is busy"}});
                    return;
                }
                auto ticket = handoffs.prepare(sid, connection->second);
                reply({{"ok", !ticket.empty()}, {"ticket", ticket}});
                return;
            }
            if (op == "cancel-handoff") {
                if (connection != coordinators.end())
                    handoffs.cancel(sid, connection->second);
                flush_events(sid);
                reply({{"ok", true}});
                return;
            }
            if ((op == "guild-command" || op == "guild-option") && connection != coordinators.end() &&
                handoffs.pending(sid, connection->second)) {
                reply({{"ok", false}, {"error", "Social session is moving between zones"}});
                return;
            }
            if (op == "leave") {
                if (connection != coordinators.end())
                    handoffs.cancel(sid, connection->second);
                deferred_events.erase(sid);
                state->leave(sid);
                peers.erase(sid);
                guilds->left();
                reply(Json{{"ok", true}});
                return;
            }
            if (op == "chat") {
                state->chat(sid, command.value("channel", 0), command.at("text"),
                            command.value("recipient", std::string{}));
                reply(Json{{"ok", true}});
                return;
            }
            if (connection != coordinators.end() && guilds->handle(sid, command, connection->second, reply))
                return;
            if (op == "command") {
                auto words = command.at("words").get<std::vector<std::string>>();
                const bool handled = state->command(sid, words);
                if (!handled)
                    diagnostics.record("command", words.empty() ? "empty" : words.front(),
                                       "unhandled_or_invalid_arguments", {{"Session", sid}, {"Arguments", words}});
                reply(Json{{"ok", handled}});
                return;
            }
            diagnostics.record("rpc", op, "unhandled", {{"Session", sid}});
            reply(Json{{"ok", false}, {"error", "Unknown social command"}});
        };
        tick();
    }
    void tick() {
        timer.expires_after(std::chrono::milliseconds(100));
        timer.async_wait([this](std::error_code error) {
            if (error)
                return;
            guilds->tick();
            std::vector<std::string> expired;
            for (auto &[sid, events] : deferred_events) {
                (void)events;
                auto peer = peers.find(sid);
                auto target = peer == peers.end() ? nullptr : peer->second.lock();
                auto owner = target ? coordinators.find(target.get()) : coordinators.end();
                if (owner == coordinators.end() || !handoffs.pending(sid, owner->second))
                    expired.push_back(sid);
            }
            for (auto &sid : expired)
                flush_events(sid);
            if (!closing)
                tick();
        });
    }
    void shutdown(std::function<void()> complete) override {
        closing = true;
        server.close();
        guilds->shutdown([this, complete = std::move(complete)](Json) {
            drained = true;
            timer.cancel();
            complete();
        });
        // Keep ticking storage retries until the host has fenced and released outstanding plans.
        timer.cancel();
        drain();
    }
    void drain() {
        if (drained)
            return;
        timer.expires_after(std::chrono::milliseconds(100));
        timer.async_wait([this](std::error_code error) {
            if (error)
                return;
            guilds->tick();
            if (!drained)
                drain();
        });
    }
};
} // namespace
ServiceLifetime social(asio::io_context &io, const Json &config) {
    return std::make_shared<Social>(io, config);
}
} // namespace vco::services
