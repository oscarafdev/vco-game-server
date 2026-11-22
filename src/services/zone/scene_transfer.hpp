#pragma once
#include "vco/game/motion.hpp"
namespace vco::services::detail {
struct SceneTransfer {
    enum class Phase { Requested, Saving, WaitingSocial, PreparingSocial, Ready, Detached };
    std::string id, zone;
    int scene;
    game::Vec3 position;
    Phase phase = Phase::Requested;
    bool cancelled = false;
    game::Clock::time_point expires = game::Clock::now() + std::chrono::seconds(15), retry{};
    Json image = Json::object(), detached = Json::object();
    std::string social_ticket;
};
} // namespace vco::services::detail
