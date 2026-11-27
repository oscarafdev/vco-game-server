#pragma once
#include "vco/diagnostics/protocol_gaps.hpp"
#include "vco/game/command_permissions.hpp"
#include "vco/game/resource_stock.hpp"
#include "vco/protocol/packets.hpp"
#include <optional>
#include <unordered_map>
namespace vco::game {
class Navigation;
class World;
class SeaWorld;
class BboQuestCatalogue;
struct Vec3 {
    float x = 0, y = 0, z = 0;
};
struct MapFrame {
    float x = 0, z = 0, width = 0, height = 0;
    int index = -1;
};
struct Scene {
    int id = 0;
    bool sea = false, ocean = false, exists = false;
    std::optional<MapFrame> frame;
    std::optional<MapFrame> path_frame;
    std::string name;
};
class Data {
    std::unordered_map<int, Scene> scenes_;
    std::unordered_map<int, std::shared_ptr<Navigation>> navigation_;

  public:
    diagnostics::ProtocolGaps diagnostics;
    const CommandPermissions command_permissions;
    Json config, creation, items, catalog, rules, npcs, monsters, quests, resources, recipes, prologue, links;
    Json character_defaults, unique_skills, tutorial_rules, trade_rules, pet_rules;
    Json stall_rules;
    Json mail_rules;
    Json social_rules;
    Json texts, sea_data, ships, prologue_pages, known_commands;
    Json actions, gestures;
    int gesture(const std::string &name) const;
    Json skill_profiles, lessons, skill_titles, owned_ship_defaults;
    Json bbo_profession_quests = Json::array();
    std::shared_ptr<const BboQuestCatalogue> bbo_quests;
    ResourceStock resource_stock;
    std::shared_ptr<World> world;
    std::shared_ptr<SeaWorld> sea_world;
    double random_unit();
    bool chance(int percent);
    int action(const std::string &code, int fallback = 0) const;
    protocol::Packets packets;
    explicit Data(const Json &settings);
    const Json *npc(int id) const;
    const Scene &scene(int id);
    std::shared_ptr<Navigation> navigation(int id);
    Json item_properties(const Json &item, int slot, std::optional<int> cost = {}) const;
    Json extend_item(Json properties, const std::string &name) const;
    Json naval_item(const Json &definition, int slot, int amount, bool cannon,
                    std::optional<int> cost = {}) const;
    Json appearance(const Json &character) const;
    bool initialize(Json &character) const;
    int skill(const Json &character, const std::string &key) const;
    Json skill_rows(const Json &character) const;
    std::int64_t experience_next(int level) const;
    Json time_state(int scene_id) const;
    std::string text(const std::string &key, const std::string &fallback,
                     std::vector<std::string> arguments = {}) const;
};
std::filesystem::path resolve_case(const std::filesystem::path &root, std::string relative);
std::unordered_map<std::string, std::string> ini_header(const std::filesystem::path &path);
std::unordered_map<std::string, std::string> ini_section(const std::filesystem::path &path,
                                                         const std::string &section);
std::string uuid();
} // namespace vco::game
