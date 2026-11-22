#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
void World::show_player(Player &player, Player &viewer) {
    auto at = player.motion.now();
    Json properties;
    if (player.sea) {
        properties = player.ship_properties();
        for (auto &key : data_.skill_profiles["PrivateShipProperties"])
            properties.erase(key.get<std::string>());
    } else {
        properties = Json::object();
        for (auto &key : data_.skill_profiles["PublicProperties"])
            if (player.properties.contains(key.get<std::string>()))
                properties[key.get<std::string>()] = player.properties[key.get<std::string>()];
    }
    int model =
        player.sea ? player.ship_type()["Model"].get<int>() : player.character().value("Role", 3001001);
    int kind = player.sea ? (player.scene / 1000 == 1000 ? 105 : 5) : 2;
    viewer.send(protocol::Writer(7).u32(player.object).u32(0).u8(kind).u32(model).data);
    viewer.send(data_.packets.properties(player.object, properties));
    viewer.send(protocol::place(player.object, at.x, player.height, at.z, player.motion.destination_x,
                                player.motion.destination_z, player.motion.speed, player.motion.heading_now(),
                                player.motion.heading, player.motion.turn, player.sea ? 0 : 14));
    viewer.send(protocol::Writer(0x27).u32(player.object).u8(1).data);
}
void World::arrive(Player &player) {
    if (!players_.contains(player.session))
        return;
    scene_members_.upsert(player.session, player.scene);
    for (auto &sid : scene_members_.members(player.scene)) {
        auto other = this->player(sid);
        if (!other || other.get() == &player || other->scene != player.scene || other->leaving)
            continue;
        show_player(player, *other);
        show_player(*other, player);
    }
}
void World::depart(Player &player) {
    if (players_.contains(player.session))
        emit(player.scene, protocol::Writer(8).u32(player.object).u32(0).data, &player);
    scene_members_.erase(player.session);
}
} // namespace vco::game
