#pragma once
#include "vco/game/player.hpp"
// Advance only a running fixture job's deadline; the production completion/revalidation path still runs.
inline void finish_work(vco::game::Player &player) {
    if (!player.work)
        throw std::runtime_error("Expected an active fixture job");
    player.work->finish = vco::game::Clock::now() - std::chrono::seconds(1);
    player.tick_work();
    if (player.work)
        throw std::runtime_error("Fixture job did not finish");
}
