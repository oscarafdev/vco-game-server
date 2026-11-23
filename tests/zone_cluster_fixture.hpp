#pragma once
#include "../src/services/zone/zone.hpp"
#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "rpc_fixture.hpp"
struct ZoneClusterFixture : RpcFixture {
    TemporaryDatabase database;
    vco::Json config = game_fixture_settings();
    unsigned short storage_port = port(), social_port = port(), west_port = port(), east_port = port();
    vco::services::ServiceLifetime storage, social, west, east;
    std::shared_ptr<vco::runtime::RpcClient> db;
    explicit ZoneClusterFixture(vco::Json permissions = {{"DevelopmentMode", true}}) {
        using vco::Json;
        config["CommandPermissions"] = std::move(permissions);
        config["DatabasePath"] = database.path.string();
        config["Endpoints"] = {{"storage", Json::array({"127.0.0.1", storage_port})},
                               {"social", Json::array({"127.0.0.1", social_port})},
                               {"zone", Json::array({"127.0.0.1", west_port})},
                               {"zone-east", Json::array({"127.0.0.1", east_port})}};
        config["ZoneRouting"] = {
            {"Default", "zone"},
            {"Scenes", {{"1032001", "zone-east"}, {"1032002", "zone-east"}, {"1032003", "zone-east"}}}};
        storage = vco::services::storage(io, config);
        social = vco::services::social(io, config);
        west = vco::services::zone(io, config);
        auto east_config = config;
        east_config["ZoneId"] = "zone-east";
        east = vco::services::zone(io, east_config);
        db = connect(storage_port);
    }
    std::shared_ptr<vco::services::detail::Zone> zone(bool eastern) const {
        return std::static_pointer_cast<vco::services::detail::Zone>(eastern ? east : west);
    }
    void stop_zones() {
        bool west_done = false, east_done = false;
        west->shutdown([&] { west_done = true; });
        east->shutdown([&] { east_done = true; });
        wait_until([&] { return west_done && east_done; });
    }
};
