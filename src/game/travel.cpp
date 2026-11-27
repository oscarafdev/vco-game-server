#include "vco/game/items.hpp"
#include "vco/game/link_area.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
namespace {
LinkArea area(const Json &link) {
    return {{link["X"], link["Z"]}, link["Radius"]};
}
bool prologue_active(const Json &c) {
    return !c["Prologue"].is_null() && c["Prologue"]["Step"] != "Completed" &&
           c["Prologue"]["Step"] != "Skipped";
}
Vec3 target(const Json &link) {
    return {link["TargetX"], link["TargetY"], link["TargetZ"]};
}
} // namespace
void Player::show_links() {
    arrival.reset();
    for (auto &link : data.links["Links"])
        if (link["Scene"] == scene && link["HasObject"].get<bool>()) {
            Json properties = {{"Name", link["Name"]},
                               {"X", link["X"]},
                               {"Y", link["Y"]},
                               {"Z", link["Z"]},
                               {"Orient", link["Orient"]}};
            if (link["ModelId"].get<int>() > 0 && data.packets.has("ModelID"))
                properties["ModelID"] = link["ModelId"];
            show_object(link["Id"], 7, link["Model"], properties, {link["X"], link["Y"], link["Z"]});
        }
}
bool Player::click_link(int id) {
    if (stall.open)
        return true;
    for (auto &link : data.links["Links"])
        if (link["Scene"] == scene && link["Id"] == id) {
            auto at = motion.now();
            if (area(link).distance({at.x, at.z}) <=
                std::max(data.links["UseRange"].get<float>(), link["Radius"].get<float>())) {
                use_link(link);
                return true;
            }
            move_to({{link["X"], link["Z"]}});
            at = motion.now();
            arrival = TravelArrival{id, scene, {at.x, at.z}};
            return true;
        }
    return false;
}
void Player::watch_link(Point from, Point to) {
    arrival.reset();
    if (auto link = first_link(data.links, scene, from, to))
        arrival = TravelArrival{(*link)["Id"], scene, from};
}
void Player::tick_travel() {
    refresh_exit();
    if (!arrival)
        return;
    if (arrival->scene != scene) {
        arrival.reset();
        return;
    }
    auto at = motion.now();
    for (auto &link : data.links["Links"])
        if (link["Id"] == arrival->link && link["Scene"] == scene) {
            auto shape = area(link);
            if (shape.distance({at.x, at.z}) <= std::max(shape.radius, 1.5f) ||
                shape.entry(arrival->previous, {at.x, at.z})) {
                use_link(link);
                return;
            }
            arrival->previous = {at.x, at.z};
            return;
        }
    arrival.reset();
}
bool Player::ready_to_sail() {
    ensure_ship();
    auto &c = character();
    std::string key, text;
    if (c["ShipHull"].get<int>() <= 0) {
        key = "hullRequired";
        text = "Repair your ship's hull at the shipyard before sailing.";
    } else if (c["ShipSail"].get<int>() <= 0) {
        key = "sailsRequired";
        text = "Repair your sails at the shipyard before sailing.";
    } else if (c["Sailors"].get<int>() <= 0) {
        key = "crewRequired";
        text = "Hire at least one healthy sailor before sailing.";
    } else if (Items(data, c).owned("IDName00004590") == 0) {
        key = "provisionsRequired";
        text = "Load provisions from the Docker before sailing.";
    } else
        return true;
    send(protocol::system_message(data.text("voyage." + key, text), 1));
    return false;
}
void Player::use_link(const Json &link) {
    arrival.reset();
    if (link["OceanExit"].get<bool>()) {
        leave_coast();
        return;
    }
    int id = link["Id"];
    auto &c = character();
    if (id == 91701 || id == 91702) {
        if (!prologue_active(c))
            return;
        if (id == 91701) {
            leave_prologue_battle();
            return;
        }
        if (c["Prologue"]["Step"] != "HighSeas" || scene != data.prologue["HighSeasScene"])
            return;
        c["Prologue"]["Step"] = "Letter";
        force_land = false;
        travel(link["TargetScene"], target(link));
        return;
    }
    if (scene_locked())
        return;
    int destination = link["TargetScene"];
    if (destination <= 0 || !data.scene(destination).exists) {
        send(protocol::system_message(link["Message"].get<std::string>().empty()
                                          ? "This way is closed."
                                          : link["Message"].get<std::string>()));
        return;
    }
    if (!sea && data.scene(destination).sea) {
        if (!ready_to_sail())
            return;
        c["LastPort"] = scene;
    }
    force_land = false;
    travel(destination, target(link));
}
bool Player::leave_prologue_battle() {
    auto &c = character();
    if (!prologue_active(c) || c["Prologue"]["Step"] != "Battle" || scene != data.prologue["BattleScene"])
        return false;
    if (protocol::client_variant(data.config) == protocol::ClientVariant::BountyBay &&
        !data.scene(data.prologue["HighSeasScene"]).exists) {
        // This BBO installation omits the legacy dedicated high-seas practice
        // map. Do not save an unreachable destination or crash the client by
        // sending it a scene identifier for which it has no resources.
        send(protocol::system_message("Client scene resource is unavailable: " +
                                      std::to_string(data.prologue["HighSeasScene"].get<int>()) + "."));
        return true;
    }
    c["Prologue"]["Step"] = "HighSeas";
    force_land = false;
    auto &at = data.prologue["HighSeasSpawn"];
    travel(data.prologue["HighSeasScene"], {at[0], at[1], at[2]});
    return true;
}
bool Player::coast_exit() {
    if (!sea || !data.scene(scene).path_frame)
        return false;
    bool route_exists = false;
    for (auto &link : data.links["Links"])
        if (link["OceanDock"].get<bool>() && link["TargetScene"] == scene)
            route_exists = true;
    if (!route_exists)
        return false;
    auto bounds = *data.scene(scene).path_frame;
    float margin = std::clamp(data.links["CoastExitMargin"].get<float>(), 0.f,
                              std::min(bounds.width, bounds.height) / 2);
    auto at = motion.now();
    return std::isfinite(at.x) && std::isfinite(at.z) &&
           (at.x <= bounds.x + margin || at.x >= bounds.x + bounds.width - margin ||
            at.z <= bounds.z + margin || at.z >= bounds.z + bounds.height - margin);
}
void Player::refresh_exit(bool force) {
    int state =
        ((prologue_active(character()) && scene == data.prologue["BattleScene"]) || coast_exit()) ? 1 : 0;
    if (force || state != leave_state) {
        leave_state = state;
        send(protocol::script("CanLeaveGroup " + std::to_string(state)));
    }
}
bool Player::leave_coast() {
    if (!sea)
        return false;
    for (auto &dock : data.links["Links"])
        if (dock["OceanDock"].get<bool>() && dock["TargetScene"] == scene) {
            if (!coast_exit()) {
                send(protocol::system_message(
                    data.text("voyage.coastExitRequired",
                              "Sail to the edge of the coastal waters before leaving for the high seas.")));
                refresh_exit(true);
                return true;
            }
            if (scene_locked() || !ready_to_sail())
                return true;
            int destination = dock["Scene"];
            auto navigation = data.navigation(destination);
            auto at = navigation ? navigation->nearest_center({dock["X"], dock["Z"]}, dock["Radius"])
                                 : std::nullopt;
            if (!data.scene(destination).ocean || !at || std::abs(at->y) >= .01f) {
                send(protocol::system_message(data.text(
                    "voyage.noSeaArrival", "No navigable arrival is available for this sea route.")));
                return true;
            }
            travel(destination, {at->x, 0, at->z});
            return true;
        }
    return false;
}
void Player::sail_off() {
    force_land = false;
    if (prologue_active(character()) && scene == data.prologue["DeckScene"]) {
        if (talking == data.prologue["Crew"] && service_range()) {
            start_prologue_battle();
        } else
            prologue_state();
        return;
    }
    if (scene_locked())
        return;
    if (!sea) {
        if (!ready_to_sail())
            return;
        character()["LastPort"] = scene;
    }
    auto at = motion.now();
    if (sea && data.scene(scene).ocean) {
        const Json *nearest = nullptr;
        float distance = std::numeric_limits<float>::infinity();
        for (auto &link : data.links["Links"])
            if (link["Scene"] == scene && link["OceanDock"].get<bool>() &&
                area(link).distance({at.x, at.z}) < distance) {
                nearest = &link;
                distance = area(link).distance({at.x, at.z});
            }
        if (nearest)
            click_link((*nearest)["Id"]);
        else
            send(protocol::system_message(
                data.text("voyage.noHarbour", "There is no available harbour in these waters.")));
        return;
    }
    for (auto &link : data.links["Links"])
        if (link["Sail"].get<bool>() &&
            ((!sea && link["Scene"] == scene) || (sea && link["TargetScene"] == scene))) {
            if (!sea) {
                use_link(link);
                return;
            }
            for (auto &landing : data.links["Links"])
                if (landing["Scene"] == scene && landing["TargetScene"] == link["Scene"] &&
                    landing["Radius"].get<float>() > 0 && !area(landing).covers({at.x, at.z})) {
                    click_link(landing["Id"]);
                    send(protocol::system_message(data.text(
                        "voyage.approachingPort", "Sailing to the landing area before going ashore.")));
                    return;
                }
            travel(link["Scene"], {link["X"], link["Y"], link["Z"]});
            return;
        }
    int destination = scene / 1000 * 1000 + (sea ? 1 : 3);
    if (!data.scene(destination).exists) {
        send(protocol::system_message("There is nowhere to sail from here."));
        return;
    }
    auto navigation = data.navigation(destination);
    travel(destination, navigation ? navigation->spawn().value_or(Vec3{}) : Vec3{});
}
} // namespace vco::game
