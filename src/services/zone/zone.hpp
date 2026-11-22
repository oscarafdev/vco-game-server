#pragma once
#include "scene_transfer.hpp"
#include "vco/game/account_directory.hpp"
#include "vco/game/actor_host.hpp"
#include "vco/game/player.hpp"
#include "vco/runtime/tick_metrics.hpp"
#include "vco/runtime/zone_routes.hpp"
#include "vco/services/services.hpp"
namespace vco::services::detail {
// Internal service state; simulation, requests and lifecycle live in separate translation units.
struct Zone : Service {
    asio::io_context &io;
    runtime::ZoneRoutes routes;
    runtime::RpcServer server;
    asio::steady_timer timer;
    runtime::TickMetrics tick_metrics;
    std::shared_ptr<runtime::RpcClient> storage, social;
    game::Data data;
    runtime::EntityIds object_ids;
    std::shared_ptr<game::AccountDirectory> directory;
    game::ActorTransactions transactions;
    struct Actor {
        std::shared_ptr<game::Player> player;
        std::weak_ptr<runtime::Peer> gateway;
        bool retiring = false;
        Json social_snapshot = Json::object();
        std::deque<Json> social_events;
        runtime::EntityIds::Lease object_id;
        std::shared_ptr<SceneTransfer> transfer;
        std::shared_ptr<game::ActorHost> account_host;
        std::string reservation_coordinator;
    };
    std::unordered_map<std::string, Actor> actors;
    std::map<runtime::Peer *, std::string> coordinators;
    std::map<std::string, std::shared_ptr<runtime::RpcClient>> remote_zones;
    struct PendingEntry {
        std::weak_ptr<runtime::Peer> gateway;
        bool cancelled = false;
    };
    std::unordered_map<std::string, std::shared_ptr<PendingEntry>> pending_entries;
    bool draining = false;
    std::size_t joining = 0;
    std::function<void()> drained;
    game::Clock::time_point next_tick = game::Clock::now();
    Zone(asio::io_context &context, const Json &config);
    ~Zone() override;
    void bind_gateway(const std::shared_ptr<runtime::Peer> &peer);
    void bind_player(const std::shared_ptr<game::Player> &player);
    void join(const std::string &sid, Json entry, const std::shared_ptr<runtime::Peer> &peer,
              runtime::Reply reply);
    void refresh_social(const std::shared_ptr<game::Player> &p, bool force = false);
    void shutdown(std::function<void()> complete) override;
    void retire(std::shared_ptr<game::Player> p, const std::string &reason = {});
    void emit(const std::string &sid, std::vector<Bytes> packets);
    void persist(std::shared_ptr<game::Player> p, runtime::Reply callback);
    void handle(Json message, runtime::Reply reply, std::shared_ptr<runtime::Peer> peer);
    void tick();
    bool request_transfer(const std::shared_ptr<game::Player> &player, int scene, game::Vec3 position);
    bool current_transfer(const std::shared_ptr<game::Player> &player,
                          const std::shared_ptr<SceneTransfer> &transfer) const;
    void tick_transfer(const std::shared_ptr<game::Player> &player,
                       const std::shared_ptr<SceneTransfer> &transfer);
    Json detach_transfer(Actor &actor, const std::string &id);
    void reserve_account(Json command, const std::shared_ptr<runtime::Peer> &peer, runtime::Reply reply);
    void finish_account(Json command, const std::shared_ptr<runtime::Peer> &peer, runtime::Reply reply);
    void remote_directory(Json command, runtime::Reply reply);
};
} // namespace vco::services::detail
