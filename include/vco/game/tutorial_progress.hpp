#pragma once
#include "vco/common.hpp"
#include <cmath>
namespace vco::game::tutorial {
struct Readiness {
    bool hull, sails, crew;
    int provisions, required;
    bool ready() const {
        return hull && sails && crew;
    }
    bool supplied() const {
        return provisions >= required;
    }
};
inline bool moved(Json &progress, float distance, const Json &rules) {
    if (progress["Step"] != "Movement" || !std::isfinite(distance) ||
        distance < rules["MovementDistance"].get<float>())
        return false;
    progress["Step"] = "Equipment";
    return true;
}
inline bool equipped(Json &progress, bool weapon, bool clothing) {
    if (progress["Step"] != "Equipment" || !weapon || !clothing)
        return false;
    progress["Step"] = "Combat";
    return true;
}
inline bool killed(Json &progress, int scene, const std::string &name, const Json &rules) {
    if (progress["Step"] != "Combat" || scene != rules["PortScene"] || name != "Turtle")
        return false;
    int required = rules["RequiredKills"];
    progress["Kills"] = std::min(required, progress.value("Kills", 0) + 1);
    if (progress["Kills"] == required)
        progress["Step"] = "Docker";
    return true;
}
inline bool talked(Json &progress, int npc, const Json &rules) {
    if (progress["Step"] != "Docker" || npc != rules["DockerId"])
        return false;
    progress["Step"] = "AcceptTask";
    return true;
}
inline bool task(Json &progress, bool accepted, bool completed) {
    auto before = progress["Step"];
    if (progress["Step"] == "AcceptTask" && (accepted || completed))
        progress["Step"] = "Report";
    if (progress["Step"] == "Report" && completed)
        progress["Step"] = "Completed";
    return progress["Step"] != before;
}
inline bool reconcile(Json &naval, Readiness ready) {
    auto before = naval["Step"];
    if ((naval["Step"] == "Provisions" || naval["Step"] == "Departure") && !ready.ready())
        naval["Step"] = "Shipwright";
    if (naval["Step"] == "Departure" && !ready.supplied())
        naval["Step"] = "Provisions";
    if (naval["Step"] == "Shipwright" && naval.value("ShipwrightVisited", false) && ready.ready())
        naval["Step"] = "Provisions";
    if (naval["Step"] == "Provisions" && ready.supplied())
        naval["Step"] = "Departure";
    return naval["Step"] != before;
}
inline bool departed(Json &naval, bool offshore, Readiness ready) {
    if (naval["Step"] != "Departure" || !offshore || !ready.ready() || !ready.supplied())
        return false;
    naval["Step"] = "Sailing";
    return true;
}
inline bool sailed(Json &naval, float distance, const Json &rules) {
    if (naval["Step"] != "Sailing" || !std::isfinite(distance) || distance <= 0)
        return false;
    naval["Distance"] =
        std::min(rules["NavalDistance"].get<float>(), naval.value("Distance", 0.f) + distance);
    if (naval["Distance"].get<float>() < rules["NavalDistance"].get<float>())
        return false;
    naval["Step"] = "Return";
    return true;
}
inline bool returned(Json &naval, bool home, bool afloat) {
    if (naval["Step"] != "Return" || !home || !afloat)
        return false;
    naval["Step"] = "Completed";
    return true;
}
} // namespace vco::game::tutorial
