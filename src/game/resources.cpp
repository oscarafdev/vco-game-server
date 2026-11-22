#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <cmath>
namespace vco::game {
void Player::resource_visible(const Json &node, bool visible) {
    if (sea || node["Scene"] != scene || node["Model"].get<int>() <= 0)
        return;
    int id = node["ObjectId"];
    if (!visible) {
        if (visible_resources.erase(id))
            send(protocol::Writer(8).u32(id).u32(0).data);
        return;
    }
    if (!visible_resources.insert(id).second)
        return;
    std::string key = node["Id"];
    send(protocol::Writer(7).u32(id).u32(0).u8(8).u32(node["Model"]).data);
    send(data.packets.properties(id, Json{{"Name", data.text("resource.name." + key, node["Name"])},
                                          {"X", node["X"]},
                                          {"Y", node["Y"]},
                                          {"Z", node["Z"]},
                                          {"Orient", node["Orient"]}}));
    send(protocol::Writer(0x27).u32(id).u8(1).data);
}
void Player::search_resources() {
    if (sea || properties.value("HP", 0) <= 0 || work || trading() || stall.open)
        return;
    auto at = motion.now();
    for (auto &node : data.resources["Nodes"]) {
        if (node["Scene"] != scene)
            continue;
        float dx = at.x - node["X"].get<float>(), dz = at.z - node["Z"].get<float>(), reach = node["Reach"];
        if (dx * dx + dz * dz <= reach * reach) {
            harvest(node);
            return;
        }
    }
    send(protocol::system_message(data.text("resource.none", "There are no harvestable resources here.")));
}
bool Player::can_harvest(const Json &node) {
    std::string skill = node["Skill"], tool = node["Tool"];
    if (!skill.empty() && data.skill(character(), skill) < node["SkillLevel"].get<int>()) {
        send(protocol::system_message(data.text(
            "resource.skill", "You need {0} at level {1} to gather this resource.",
            {data.text("skill.name." + skill, skill), std::to_string(node["SkillLevel"].get<int>())})));
        return false;
    }
    if (!tool.empty()) {
        bool owned = false;
        Items items(data, character());
        for (int view : {1, 2, 3, 4})
            for (auto &item : items.slots(view))
                if (item["Name"] == tool && item.value("Amount", 1) > 0)
                    owned = true;
        if (!owned) {
            send(protocol::system_message(data.text("resource.tool", "You need the gathering tool: {0}.",
                                                    {data.text("item.name." + tool, tool)})));
            return false;
        }
    }
    if (!can_receive(Json::array({product(node["Item"], node["Amount"])}))) {
        send(protocol::system_message(
            data.text("item.noCapacity", "Your bag has no free space or carrying capacity.")));
        return false;
    }
    return true;
}
void Player::harvest(const Json &node) {
    if (work || sea || properties.value("HP", 0) <= 0 || node["Scene"] != scene || trading() || stall.open)
        return;
    auto at = motion.now();
    float dx = at.x - node["X"].get<float>(), dz = at.z - node["Z"].get<float>(), reach = node["Reach"];
    if (dx * dx + dz * dz > reach * reach || !can_harvest(node))
        return;
    if (!data.resource_stock.available(node, Clock::now())) {
        send(protocol::system_message(
            data.text("resource.empty", "This resource is depleted. Wait for it to regrow.")));
        return;
    }
    pending_talk = pending_resource = 0;
    close_menu();
    stop();
    auto found = std::find(data.actions.begin(), data.actions.end(), "216");
    int action = found == data.actions.end() ? 0 : found - data.actions.begin();
    send(protocol::Writer(0x11).u32(1).u16(action).zeros(8).data);
    work = Work{"harvest", node["Id"], scene,
                Clock::now() + std::chrono::milliseconds(node["Milliseconds"].get<int>())};
    std::string key = node["Id"];
    send(protocol::system_message(data.text("resource.start", "Gathering {0}. Stay still for {1} seconds.",
                                            {data.text("resource.name." + key, node["Name"]),
                                             std::to_string(node["Milliseconds"].get<int>() / 1000)})));
}
void Player::approach_resource() {
    if (!pending_resource)
        return;
    for (auto &node : data.resources["Nodes"])
        if (node["ObjectId"] == pending_resource) {
            if (sea || properties.value("HP", 0) <= 0 || node["Scene"] != scene) {
                pending_resource = 0;
                return;
            }
            if (!data.resource_stock.available(node, Clock::now())) {
                pending_resource = 0;
                send(protocol::system_message(
                    data.text("resource.empty", "This resource is depleted. Wait for it to regrow.")));
                return;
            }
            auto at = motion.now();
            Point target{node["X"], node["Z"]};
            float radius = node["Reach"], distance = std::hypot(at.x - target.x, at.z - target.z);
            if (distance <= radius) {
                pending_resource = 0;
                harvest(node);
                return;
            }
            auto destination =
                route.empty() ? Point{motion.destination_x, motion.destination_z} : route.back();
            if (std::hypot(destination.x - target.x, destination.z - target.z) <= radius * .9f)
                return;
            auto navigation = data.navigation(scene);
            auto path =
                navigation ? navigation->to_range({at.x, at.z}, target, height, radius * .85f) : std::nullopt;
            if (!path) {
                pending_resource = 0;
                stop();
                return;
            }
            route.assign(path->begin(), path->end());
            next_segment();
            return;
        }
    pending_resource = 0;
}
} // namespace vco::game
