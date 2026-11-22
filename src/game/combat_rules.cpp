#include "vco/game/world.hpp"
#include <cmath>
#include <random>
namespace vco::game {
double Data::random_unit() {
    static thread_local std::mt19937_64 engine{std::random_device{}()};
    return std::generate_canonical<double, 53>(engine);
}
bool Data::chance(int percent) {
    return percent > 0 && random_unit() * 100 < percent;
}
int Data::action(const std::string &code, int fallback) const {
    auto found = std::find(actions.begin(), actions.end(), code);
    return found == actions.end() ? fallback : int(found - actions.begin());
}
int reduced(int value, int percent) {
    return std::max(0, value * std::max(0, 100 - percent) / 100);
}
std::string damage_text(int amount) {
    auto text = std::to_string(amount);
    text.insert(text.begin(), '-');
    return text;
}
int damage(Data &data, int attack, int defence, int percent) {
    attack = std::max(1, attack);
    defence = std::max(0, defence);
    double raw = double(attack) * attack / (attack + defence);
    double spread = 1 + (data.random_unit() * 2 - 1) *
                            std::max(0, data.rules["Combat"]["DamageSpreadPercent"].get<int>()) / 100.0;
    return std::max(1, int(std::nearbyint(raw * spread * percent / 100.0)));
}
bool hits(Data &data, int hit, int dodge) {
    return data.chance(
        std::clamp(hit - dodge, std::clamp(data.rules["Combat"]["HitFloorPercent"].get<int>(), 0, 100), 100));
}
int Monster::weakened_by(const std::string &name) const {
    auto found = weakened.find(name);
    return found != weakened.end() && found->second.second > Clock::now() ? found->second.first : 0;
}
} // namespace vco::game
