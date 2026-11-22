#include "vco/game/sea_world.hpp"
#include <cmath>
#include <numbers>
namespace vco::game {
double relative_bearing(int heading, float dx, float dz) {
    double relative = std::fmod(std::atan2(dx, dz) * 1800.0 / std::numbers::pi - heading, 3600.0);
    if (relative > 1800)
        relative -= 3600;
    if (relative <= -1800)
        relative += 3600;
    return relative;
}
int sea_hits(Data &data, int balls, int percent) {
    int hits = 0;
    for (int i = 0; i < balls; ++i)
        if (data.chance(percent))
            ++hits;
    return hits;
}
VolleyDamage volley_damage(Data &data, int hits, int attack, const Json &ball, int hull_armour,
                           int sail_armour, int percent) {
    if (hits <= 0)
        return {};
    double power = double(hits) * std::max(0, attack) * percent / 100.0;
    auto damage = [&](const char *kind, int armour) {
        return ball[kind].get<double>() <= 0
                   ? 0
                   : std::max(hits,
                              int(std::nearbyint(power * ball[kind].get<double>())) - std::max(0, armour));
    };
    double crew = power * std::max(0.0, ball["Sailor"].get<double>());
    int sailors = int(std::floor(crew));
    if (data.random_unit() < crew - sailors)
        ++sailors;
    return {damage("Hull", hull_armour), damage("Sail", sail_armour), sailors};
}
} // namespace vco::game
