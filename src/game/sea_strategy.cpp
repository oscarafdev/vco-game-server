#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
void Player::set_sail(float fraction) {
    int level = int(std::nearbyint((std::clamp(fraction, .3f, 1.f) - .3f) / .0875f));
    sail = std::min(1.f, .3f + std::clamp(level, 0, 8) * .0875f);
    if (sea) {
        set("ShipSpeedAdj", sea_stance == 1 ? .3f : sail);
        reissue_ship_move();
    }
}
void Player::reissue_ship_move() {
    if (!sea)
        return;
    int previous = motion.heading_now();
    auto at = motion.now();
    motion.move_to(motion.destination_x, motion.destination_z);
    motion.speed = ship_speed();
    motion.turn = ship_turn();
    send(protocol::place(1, at.x, height, at.z, motion.destination_x, motion.destination_z, motion.speed,
                         previous, motion.heading, motion.turn));
    data.world->emit(scene,
                     protocol::place(object, at.x, height, at.z, motion.destination_x, motion.destination_z,
                                     motion.speed, previous, motion.heading, motion.turn),
                     this);
}
void Player::sea_strategy(int stance, int seconds) {
    sea_stance = stance;
    stance_until = Clock::now() + std::chrono::seconds(seconds);
    auto update = data.packets.known(
        Json{{"MarineStrategy", sea_stance}, {"ShipSpeedAdj", sea_stance == 1 ? .3f : sail}});
    send(data.packets.properties(1, update));
    update.erase("ShipSpeedAdj");
    data.world->emit(scene, data.packets.properties(object, update), this);
    reissue_ship_move();
}
void Player::clear_sea_strategy(bool reissue) {
    if (sea_stance == 0)
        return;
    sea_stance = 0;
    stance_until = {};
    if (!sea)
        return;
    send(data.packets.properties(1, data.packets.known(Json{{"MarineStrategy", 0}, {"ShipSpeedAdj", sail}})));
    data.world->emit(scene, data.packets.properties(object, data.packets.known(Json{{"MarineStrategy", 0}})),
                     this);
    if (reissue)
        reissue_ship_move();
}
} // namespace vco::game
