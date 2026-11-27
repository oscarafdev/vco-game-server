#include "vco/game/player.hpp"
#include "vco/game/scene_arrival.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
void Player::show_object(int id, int kind, int model, Json props, Vec3 at) {
    send(protocol::Writer(7).u32(id).u32(0).u8(kind).u32(model).data);
    send(data.packets.properties(id, props));
    send(protocol::place(id, at.x, at.y, at.z, at.x, at.z));
    send(protocol::Writer(0x27).u32(id).u8(1).data);
}
void Player::clear_scene_interactions() {
    stop_stall();
    close_booth();
    stall.view_open = false;
    cancel_trade();
    trade.requested.reset();
    selected_player = exchange_target = 0;
}
void Player::enter_scene(int id, std::optional<Vec3> position) {
    clear_scene_interactions();
    tutorial_ready = false;
    tutorial_origin.reset();
    naval_tutorial_origin.reset();
    accepted_journal.reset();
    objective_journal.reset();
    completed_journal.reset();
    tracked_journal.reset();
    available_tasks = Json::array();
    letter_table.reset();
    parcel_table.reset();
    scene = id;
    auto arrival = resolve_scene_arrival(data, id, position, force_land);
    sea = arrival.sea;
    auto at = arrival.position;
    height = at.y;
    motion = {at.x, at.z, at.x, at.z, data.config["World"]["RunSpeed"].get<float>()};
    const bool bbo = protocol::client_variant(data.config) == protocol::ClientVariant::BountyBay;
    const auto native = protocol::client_scene_id(protocol::client_variant(data.config), id);
    send(protocol::Writer(3).u32(bbo ? 42 : 1).u32(bbo ? 1 : 0).u32(0).u32(native).data);
    int model = sea ? ship_type()["Model"].get<int>() : character().value("Role", 3001001);
    show_object(1, sea ? (id / 1000 == 1000 ? 104 : 4) : 1, model, sea ? ship_properties() : properties, at);
    scene_state();
    for (auto &npc : data.npcs) {
        if (npc.value("Scene", 0) != id)
            continue;
        int role = npc.value("Model", 0);
        Json p = {{"Name", npc["Name"]}, {"Model", role},         {"Photo", role}, {"SelectState", 23},
                  {"ActionSet", 0},      {"CollideRadius", 0.5f}, {"HP", 100},     {"MaxHP", 100},
                  {"RatioHP", 100},      {"RatioSP", 100},        {"Level", 1}};
        if (!npc.value("ChatSet", std::string{}).empty())
            p["ChatSet"] = npc["ChatSet"];
        show_object(npc["Id"], 3, role, p, {npc["X"], npc["Y"], npc["Z"]});
    }
    state_tables();
    if (!sea)
        data.world->show(*this);
    show_links();
    refresh_exit(true);
    visible_resources.clear();
    for (auto &node : data.resources["Nodes"])
        if (data.resource_stock.available(node, Clock::now()))
            resource_visible(node, true);
    if (!inventory_sent) {
        inventory_sent = true;
        inventory();
    }
    ship_views();
    refresh_stats();
    show_pet();
    if (sea && (character()["Prologue"].is_null() || character()["Prologue"].value("ShipReceived", false)))
        data.sea_world->show(*this);
}
void Player::scene_state() {
    protocol::Writer packet(12);
    auto state = data.time_state(scene);
    state["Name"] = data.scene(scene).name;
    data.packets.values(packet, state);
    send(packet.data);
}
} // namespace vco::game
