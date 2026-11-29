#include "vco/game/character_appearance.hpp"
#include "vco/game/data.hpp"
#include "vco/game/equipment_state.hpp"
#include "vco/game/items.hpp"
#include "vco/game/quest_rules.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
#include <algorithm>
#include <cmath>
#include <openssl/rand.h>
namespace vco::game {
namespace {
std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return value;
}
std::string trim(std::string text) {
    auto first = text.find_first_not_of(" \r\n\t");
    auto last = text.find_last_not_of(" \r\n\t");
    return first == std::string::npos ? "" : text.substr(first, last - first + 1);
}
void object(Json &c, const char *name) {
    if (!c.contains(name) || c[name].is_null())
        c[name] = Json::object();
}
void array(Json &c, const char *name) {
    if (!c.contains(name) || c[name].is_null())
        c[name] = Json::array();
}
} // namespace
std::string uuid() {
    std::array<unsigned char, 16> bytes{};
    if (RAND_bytes(bytes.data(), bytes.size()) != 1)
        throw std::runtime_error("Random generator failed");
    constexpr char hex[] = "0123456789abcdef";
    std::string out;
    for (auto c : bytes) {
        out += hex[c >> 4];
        out += hex[c & 15];
    }
    return out;
}
const Json *Data::npc(int id) const {
    for (const auto &entry : npcs)
        if (entry.at("Id") == id)
            return &entry;
    return nullptr;
}
std::filesystem::path resolve_case(const std::filesystem::path &root, std::string relative) {
    std::replace(relative.begin(), relative.end(), '\\', '/');
    auto path = root;
    for (auto &part : std::filesystem::path(relative)) {
        auto exact = path / part;
        if (std::filesystem::exists(exact)) {
            path = exact;
            continue;
        }
        bool found = false;
        if (std::filesystem::is_directory(path))
            for (auto &entry : std::filesystem::directory_iterator(path))
                if (lower(entry.path().filename().string()) == lower(part.string())) {
                    path = entry.path();
                    found = true;
                    break;
                }
        if (!found)
            return exact;
    }
    return path;
}
std::unordered_map<std::string, std::string> ini_header(const std::filesystem::path &path) {
    return ini_section(path, "");
}
std::unordered_map<std::string, std::string> ini_section(const std::filesystem::path &path,
                                                         const std::string &selected) {
    std::unordered_map<std::string, std::string> result;
    std::ifstream input(path);
    std::string line;
    bool active = selected.empty();
    while (std::getline(input, line)) {
        line = trim(line.substr(0, line.find(';')));
        line = line.substr(0, line.find("//"));
        if (line.empty())
            continue;
        if (line[0] == '[') {
            auto expected = std::string("[");
            expected += lower(selected);
            expected += ']';
            active = lower(line) == expected;
            continue;
        }
        if (!active)
            continue;
        auto equal = line.find('=');
        auto key = lower(trim(line.substr(0, equal)));
        result[key] = equal == std::string::npos ? "" : trim(line.substr(equal + 1));
    }
    return result;
}
Data::Data(const Json &settings)
    : diagnostics(settings, settings.value("ZoneId", std::string("zone"))), command_permissions(settings),
      config(settings), creation(read_json("data/game/creation.json")),
      items(read_json("data/game/items.json")), catalog(read_json("data/game/itemprops.json")),
      rules(read_json("data/contracts/rules.json")), npcs(read_json("data/contracts/npcs.json")),
      monsters(read_json("data/contracts/monsters.json")), quests(read_json("data/contracts/quests.json")),
      resources(read_json("data/contracts/resources.json")),
      recipes(read_json("data/contracts/recipes.json")), prologue(read_json("data/contracts/prologue.json")),
      links(read_json("data/contracts/scene-links.json")), packets("data") {
    character_defaults = read_json("data/contracts/character-defaults.json");
    tutorial_rules = read_json("data/contracts/tutorial.json");
    trade_rules = read_json("data/contracts/trade.json");
    pet_rules = read_json("data/contracts/pet.json");
    unique_skills = read_json("data/contracts/UniqueSkillCatalog.json");
    sea_data = read_json("data/contracts/sea.json");
    ships = read_json("data/contracts/ships.json");
    prologue_pages = read_json("data/contracts/prologue-pages.json");
    known_commands = read_json("data/contracts/commands.json");
    stall_rules = read_json("data/contracts/stall.json");
    mail_rules = read_json("data/contracts/mail.json");
    social_rules = read_json("data/contracts/social.json");
    actions = read_json("data/contracts/actions.json");
    gestures = read_json("data/contracts/gestures.json");
    skill_profiles = read_json("data/contracts/skill-profiles.json");
    lessons = read_json("data/contracts/Lessons.json");
    skill_titles = read_json("data/contracts/skill-titles.json");
    owned_ship_defaults = read_json("data/contracts/ship-defaults.json");
    validate_quests(*this);
    for (std::size_t index = 0; index < resources["Nodes"].size(); ++index)
        resources["Nodes"][index]["ObjectId"] = 0x6e000000 + index;
    auto language = config.value("Language", std::string("es"));
    auto path = std::filesystem::path("data/localization") / (language + ".json");
    texts = std::filesystem::exists(path) ? read_json(path) : Json::object();
    world = std::make_shared<World>(*this);
    sea_world = std::make_shared<SeaWorld>(*this);
}
const Scene &Data::scene(int id) {
    if (auto found = scenes_.find(id); found != scenes_.end())
        return found->second;
    auto root = config.at("ResourcePath").get<std::string>();
    auto map = ini_header(resolve_case(root, "ini/window/map/" + std::to_string(id) + ".ini"));
    auto header = ini_header(resolve_case(root, "ini/scenes/" + std::to_string(id) + ".ini"));
    Scene result;
    result.id = id;
    result.exists = std::filesystem::exists(resolve_case(root, "ini/scenes/" + std::to_string(id) + ".ini"));
    result.ocean = map.contains("public_sea") || map["maptype"] == "3";
    result.sea = result.ocean || (header.contains("sea") && !header.contains("city"));
    result.name = map["name"];
    if (map.contains("centerx") && map.contains("centerz") && map.contains("width") &&
        map.contains("height")) {
        MapFrame frame{std::stof(map["centerx"]), std::stof(map["centerz"]), std::stof(map["width"]),
                       std::stof(map["height"]), map.contains("mapindex") ? std::stoi(map["mapindex"]) : -1};
        if (frame.width > 0 && frame.height > 0)
            result.frame = frame;
    }
    auto path = ini_section(resolve_case(root, "ini/window/map/" + std::to_string(id) + ".ini"), "Path");
    if (path.contains("centerx") && path.contains("centerz") && path.contains("width") &&
        path.contains("height")) {
        MapFrame frame{std::stof(path["centerx"]), std::stof(path["centerz"]), std::stof(path["width"]),
                       std::stof(path["height"]), -1};
        if (frame.width > 0 && frame.height > 0)
            result.path_frame = frame;
    }
    return scenes_.emplace(id, result).first->second;
}
Json Data::item_properties(const Json &item, int slot, std::optional<int> cost) const {
    auto name = item.value("Name", std::string{});
    Json result = {{"Name", name},
                   {"Index", slot},
                   {"Amount", item.value("Amount", 1)},
                   {"Photo", item.value("Photo", 0)},
                   {"Kind", 1},
                   {"ItemType", 1}};
    if (!cost && mail_rules["Paper"]["Name"] == name) {
        result["Kind"] = mail_rules["Paper"]["Kind"];
        result["PaperType"] = mail_rules["Paper"]["PaperType"];
        result["MaxLen"] = mail_rules["Paper"]["MaxLength"];
    }
    if (cost) {
        result["Cost"] = *cost;
        result["ShowPrice"] = *cost;
    } else if (item.value("Cost", 0) > 0)
        result["Cost"] = item["Cost"];
    result = extend_item(std::move(result), name);
    if (!cost && catalog.contains(name)) {
        int maximum = equipment_maximum(*this, item);
        if (maximum > 0)
            result["DFG"] = equipment_durability(*this, item);
    }
    return result;
}
Json Data::extend_item(Json properties, const std::string &name) const {
    if (catalog.contains(name))
        for (auto it = catalog[name].begin(); it != catalog[name].end(); ++it)
            if (packets.accepts(it.key(), it.value()))
                properties[it.key()] = it.value();
    return packets.known(properties);
}
Json Data::appearance(const Json &c) const {
    Json result = {{"BodyType", c.value("Body", 3401001)},
                   {"TexColor", 0},
                   {"Hat", 0},
                   {"CapColor", 0},
                   {"LeftHand", 0},
                   {"RightHand", 0},
                   {"ActionSet", 0}};
    if (!c.contains("Bags") || !c["Bags"].contains("4"))
        return result;
    bool female = female_character(c);
    for (auto &item : c["Bags"]["4"]) {
        auto name = item.value("Name", std::string{});
        if (!catalog.contains(name))
            continue;
        auto &p = catalog[name];
        int model = p.value(female ? "WearModelF" : "WearModel", 0);
        if (!model)
            continue;
        auto prop = p.value("WearProp", std::string{});
        if (prop == "BodyType") {
            result[prop] = model;
            result["TexColor"] = p.value("WearColor", 0);
        } else if (prop == "Hat") {
            result[prop] = model;
            result["CapColor"] = p.value("WearColor", 0);
        } else if (prop == "LeftHand" || prop == "RightHand") {
            result[prop] = model;
            if (prop == "RightHand") {
                int kind = p.value("Kind", 0);
                result["ActionSet"] = kind == 5 ? 4 : kind == 6 ? 2 : kind == 7 ? 1 : kind == 8 ? 5 : 0;
            }
        }
    }
    return result;
}
int Data::skill(const Json &c, const std::string &key) const {
    auto it = std::find(creation["Skills"].begin(), creation["Skills"].end(), key);
    if (it != creation["Skills"].end() && c.contains("Skills")) {
        int index = it - creation["Skills"].begin();
        for (auto &s : c["Skills"])
            if (s["Id"] == index)
                return s.value("Level", 1);
        return 0;
    }
    return c.contains("LearnedSkills") ? c["LearnedSkills"].value(key, 0) : 0;
}
bool Data::initialize(Json &c) const {
    auto before = c;
    for (auto it = character_defaults.begin(); it != character_defaults.end(); ++it)
        if (!c.contains(it.key()))
            c[it.key()] = it.value();
    for (auto name : {"LearnedSkills", "SkillExperience", "Shortcuts", "Warehouse", "PendingLoot"})
        object(c, name);
    for (auto name : {"Skills", "AdvancedSkills", "UniqueSkills", "Quests", "CompletedQuests", "Titles",
                      "Friends", "Blacklist", "Parcels"})
        array(c, name);
    normalize_character_appearance(c, creation);
    if (c.value("Money", -1) < 0)
        c["Money"] = config["World"]["StartMoney"];
    for (auto &initial : rules["Skills"]["InitialSkills"]) {
        std::string key = initial;
        auto it = std::find(creation["Skills"].begin(), creation["Skills"].end(), key);
        int named = c["LearnedSkills"].value(key, 0);
        if (it == creation["Skills"].end()) {
            if (named < 1)
                c["LearnedSkills"][key] = 1;
            continue;
        }
        int index = it - creation["Skills"].begin();
        bool found = false;
        for (auto &entry : c["Skills"])
            if (entry["Id"] == index) {
                entry["Level"] = std::max(entry.value("Level", 1), std::max(1, named));
                found = true;
                break;
            }
        if (!found)
            c["Skills"].push_back({{"Id", index}, {"Level", std::max(1, named)}});
        c["LearnedSkills"].erase(key);
    }
    if (!c.value("StarterShortcutsInitialized", false)) {
        if (c["Shortcuts"].empty())
            c["Shortcuts"] = creation["InitialShortcuts"];
        c["StarterShortcutsInitialized"] = true;
    }
    for (auto &shortcut : c["Shortcuts"])
        if (shortcut.value("Kind", 0) == 1 && shortcut.value("Name", std::string{}).starts_with("NEW_"))
            shortcut["Kind"] = 3;
    if (!c.contains("Items") || c["Items"].is_null()) {
        c["Items"] = Json::object();
        int index = 0;
        for (auto &item : items["StarterItems"])
            c["Items"][std::to_string(++index)] = item;
    }
    if (!c.contains("Bags") || c["Bags"].is_null()) {
        c["Bags"] = Json::object();
        c["Bags"]["1"] = Json::object();
        int index = 0;
        for (auto &item : items["StarterEquipment"])
            c["Bags"]["1"][std::to_string(++index)] = item;
    }
    for (auto key : {"1", "2", "4", "8"})
        object(c["Bags"], key);
    auto ensure = [&](Json &item) {
        auto name = item.value("Name", std::string{});
        int maximum = catalog.contains(name) ? catalog[name].value("DFGMax", 0) : 0;
        if (maximum <= 0)
            return;
        if (!item.contains("InstanceId") || item["InstanceId"].is_null() || item["InstanceId"] == "")
            item["InstanceId"] = uuid();
        if (!item.contains("WearLoss") || item["WearLoss"].is_null()) {
            int loss = c.contains("Wear") && !c["Wear"].is_null() ? c["Wear"].value(name, 0) : 0;
            item["WearLoss"] = std::clamp(loss, 0, maximum);
        }
    };
    for (auto &item : c["Items"])
        ensure(item);
    for (auto &bag : c["Bags"])
        for (auto &item : bag)
            ensure(item);
    for (auto &item : c["Warehouse"])
        ensure(item);
    for (auto &parcel : c["Parcels"])
        if (parcel.contains("Item"))
            ensure(parcel["Item"]);
    if (c.contains("Wear"))
        c["Wear"] = nullptr;
    Items(*this, c).stow_supplies();
    if (c.value("RulesVersion", 0) < 1) {
        c["RulesVersion"] = 1;
        c["ShipHull"] = -1;
        c["ShipSail"] = -1;
        if (c["Fleet"].is_array())
            for (auto &ship : c["Fleet"]) {
                ship["Hull"] = -1;
                ship["Sail"] = -1;
            }
    }
    auto born = rules["Skills"].value("BornPromoted", std::string{});
    if (!born.empty() && skill(c, born) > 0 &&
        std::find(c["AdvancedSkills"].begin(), c["AdvancedSkills"].end(), born) == c["AdvancedSkills"].end())
        c["AdvancedSkills"].push_back(born);
    std::sort(c["AdvancedSkills"].begin(), c["AdvancedSkills"].end());
    for (auto &entry : c["UniqueSkills"]) {
        auto key = entry["Key"].get<std::string>();
        auto &ultimate = skill_profiles["UltimateStunts"];
        bool final = std::find(ultimate.begin(), ultimate.end(), key) != ultimate.end();
        entry["Level"] = std::clamp(
            entry.value("Level", 1), 1,
            rules["Skills"].value(final ? "UltimateStuntLevelMax" : "StuntLevelMax", final ? 1 : 10));
    }
    for (auto &row : skill_rows(c)) {
        auto key = row[0].get<std::string>();
        bool promoted = std::find(c["AdvancedSkills"].begin(), c["AdvancedSkills"].end(), key) !=
                        c["AdvancedSkills"].end();
        int cap = rules["Skills"].value(promoted ? "PhaseTwoCap" : "PhaseOneCap", promoted ? 100 : 31);
        int current = skill(c, key);
        if (current > cap) {
            auto index = std::find(creation["Skills"].begin(), creation["Skills"].end(), key) -
                         creation["Skills"].begin();
            if (index < int(creation["Skills"].size())) {
                for (auto &entry : c["Skills"])
                    if (entry["Id"] == index)
                        entry["Level"] = cap;
            } else
                c["LearnedSkills"][key] = cap;
            current = cap;
        }
        auto maximum = experience_next(std::max(1, current));
        if (c["SkillExperience"].value(key, 0) >= maximum)
            c["SkillExperience"][key] = 0;
    }
    return c != before;
}
Json Data::skill_rows(const Json &c) const {
    Json rows = Json::array();
    std::vector<std::string> keys;
    for (auto &skill : c["Skills"]) {
        int index = skill["Id"];
        if (index >= 0 && index < int(creation["Skills"].size()))
            keys.push_back(creation["Skills"][index]);
    }
    for (auto it = c["LearnedSkills"].begin(); it != c["LearnedSkills"].end(); ++it)
        if (std::find(keys.begin(), keys.end(), it.key()) == keys.end())
            keys.push_back(it.key());
    for (auto &key : keys) {
        int level = skill(c, key);
        auto maximum = experience_next(std::max(1, level));
        int points = level <= 0 ? 0
                                : rules["Skills"].value("StuntPointsAtLearning", 1) +
                                      level / std::max(1, rules["Skills"].value("LevelsPerStuntPoint", 4));
        for (auto &entry : c["UniqueSkills"])
            for (auto &definition : unique_skills)
                if (definition["Key"] == entry["Key"] && definition["Skill"] == key)
                    points -= entry.value("Level", 1);
        rows.push_back({key, level, c["SkillExperience"].value(key, 0), maximum, std::max(0, points)});
    }
    return rows;
}
std::int64_t Data::experience_next(int level) const {
    auto next = std::int64_t(level) + 1;
    std::int64_t result = rules["Skills"].value("ExperienceFactor", 50);
    for (int i = 0; i < 3; ++i) {
        if (next > 0 && result > 2147483647 / next)
            return 2147483647;
        result *= next;
    }
    return std::min<std::int64_t>(2147483647, result);
}
} // namespace vco::game
