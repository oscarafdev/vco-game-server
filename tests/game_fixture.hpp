#pragma once
#include "vco/common.hpp"
#include <cstdlib>
inline vco::Json game_fixture_settings() {
    auto config = vco::read_json("config/server.example.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    return config;
}
