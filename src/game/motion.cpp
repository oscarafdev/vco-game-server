#include "vco/game/motion.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
Vec3 Motion::now() const {
    float dx = destination_x - x, dz = destination_z - z, distance = std::hypot(dx, dz);
    if (distance < 1e-6f)
        return {destination_x, 0, destination_z};
    float elapsed = std::chrono::duration<float>(Clock::now() - started).count();
    float fraction = std::min(1.f, elapsed * speed / distance);
    if (fraction >= 1.f)
        return {destination_x, 0, destination_z};
    return {x + dx * fraction, 0, z + dz * fraction};
}
void Motion::move_to(float target_x, float target_z) {
    int previous = heading_now();
    auto at = now();
    x = at.x;
    z = at.z;
    destination_x = target_x;
    destination_z = target_z;
    start_heading = previous;
    float dx = target_x - x, dz = target_z - z;
    if (dx * dx + dz * dz > 1e-6f) {
        auto angle = std::atan2(target_x - x, target_z - z) * 1800.0 / 3.141592653589793;
        heading = int(std::nearbyint(angle < 0 ? angle + 3600 : angle)) % 3600;
    } else
        heading = previous;
    started = Clock::now();
}
int Motion::heading_now() const {
    if (turn <= 0)
        return heading;
    float difference = std::fmod(heading - start_heading, 3600.f);
    if (difference > 1800)
        difference -= 3600;
    if (difference <= -1800)
        difference += 3600;
    float turned = turn * std::chrono::duration<float>(Clock::now() - started).count();
    if (turned >= std::abs(difference))
        return heading;
    float current = start_heading + (difference < 0 ? -turned : turned);
    return (int(std::nearbyint(current)) % 3600 + 3600) % 3600;
}
void Motion::face(float target_x, float target_z) {
    auto at = now();
    move_to(target_x, target_z);
    move_to(at.x, at.z);
}
} // namespace vco::game
