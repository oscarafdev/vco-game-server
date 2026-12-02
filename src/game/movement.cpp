#include "vco/game/link_area.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
void Player::move_to(std::vector<Point> points) {
    if (points.empty() || stall.open)
        return;
    cancel_interaction();
    sitting = false;
    close_menu();
    route.clear();
    auto current = motion.now();
    Point from{current.x, current.z};
    arrival.reset();
    auto navigation = data.navigation(scene);
    for (auto to : points) {
        auto leg = navigation ? navigation->route(from, to, height) : std::nullopt;
        if (!leg)
            if (auto gate = first_link(data.links, scene, from, to))
                leg = navigation ? navigation->to_range(from, {(*gate)["X"], (*gate)["Z"]}, height,
                                                        (*gate)["Radius"])
                                 : std::nullopt;
        if (!leg) {
            stop();
            return;
        }
        for (auto point : *leg)
            route.push_back(point);
        from = leg->back();
    }
    next_segment();
}
void Player::next_segment() {
    if (route.empty())
        return;
    auto destination = route.front();
    route.pop_front();
    auto at = motion.now();
    watch_link({at.x, at.z}, destination);
    int before = motion.heading_now();
    int course = motion.heading;
    motion.move_to(destination.x, destination.z);
    if (!sea) {
        end_state("IsUSAxe3");
        end_state("IsUSShot4");
    } else if (sea_stance == 2 || sea_stance == 3) {
        int turned = std::abs(motion.heading - course) % 3600;
        if (std::min(turned, 3600 - turned) > 50) {
            clear_sea_strategy(false);
            send(protocol::system_message(
                data.text("voyage.courseChanged", "You changed course and lost your speed."), 1));
        }
    }
    bool walk = walking ||
                properties.value("Load", 0.f) * 100 >
                    properties.value("LoadMax", 100.f) * data.rules["Character"].value("RunLoadPercent", 70);
    motion.speed = sea ? ship_speed() : walk ? 1.6f : data.config["World"]["RunSpeed"].get<float>();
    motion.turn = sea ? ship_turn() : 0;
    send(protocol::place(1, at.x, height, at.z, destination.x, destination.z, motion.speed, before,
                         motion.heading, motion.turn,
                         sea    ? 0
                         : walk ? 12
                                : 14));
    data.world->emit(scene,
                     protocol::place(object, at.x, height, at.z, destination.x, destination.z, motion.speed,
                                     before, motion.heading, motion.turn,
                                     sea    ? 0
                                     : walk ? 12
                                            : 14),
                     this);
}
void Player::tick_movement() {
    auto at = motion.now();
    if (!sea)
        if (auto navigation = data.navigation(scene))
            height = navigation->height({at.x, at.z}).value_or(height);
    if (at.x == motion.destination_x && at.z == motion.destination_z && !route.empty()) {
        int previous_scene = scene;
        tick_travel();
        if (scene == previous_scene && !leaving)
            next_segment();
    }
}
void Player::stop() {
    arrival.reset();
    route.clear();
    auto at = motion.now();
    motion.move_to(at.x, at.z);
    send(protocol::place(1, at.x, height, at.z, at.x, at.z, 0, motion.heading, motion.heading, motion.turn));
    data.world->emit(scene,
                     protocol::place(object, at.x, height, at.z, at.x, at.z, 0, motion.heading,
                                     motion.heading, motion.turn),
                     this);
}
} // namespace vco::game
