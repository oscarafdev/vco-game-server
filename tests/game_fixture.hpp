#pragma once
#include "vco/common.hpp"
#include <cstdlib>
inline vco::Json game_fixture_settings() {
    auto config = vco::read_json("config/server.example.json");
    config["ProtocolDiagnostics"] = {{"Enabled", false}};
    // Individual gameplay fixtures deliberately exercise administrative setup commands.
    // Public templates and permission-specific fixtures remain closed by default.
    config["CommandPermissions"] = {{"DevelopmentMode", true}};
    config["Authentication"] = {{"Mode", "development"}};
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    return config;
}
