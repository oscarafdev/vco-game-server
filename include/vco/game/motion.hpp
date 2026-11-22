#pragma once
#include "vco/game/data.hpp"
#include <chrono>
namespace vco::game {
using Clock = std::chrono::steady_clock;
struct Motion {
    float x = 0, z = 0, destination_x = 0, destination_z = 0, speed = 4;
    int heading = 0, turn = 0;
    Clock::time_point started = Clock::now();
    float start_heading = 0;
    Vec3 now() const;
    int heading_now() const;
    void move_to(float target_x, float target_z);
    void face(float target_x, float target_z);
};
} // namespace vco::game
