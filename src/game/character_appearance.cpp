#include "vco/game/character_appearance.hpp"

namespace vco::game {
namespace {
const Json *choice(const Json &table, int id) {
    for (const auto &entry : table)
        if (entry.at("Id") == id)
            return &entry;
    return nullptr;
}
int compatible(const Json &table, int selected, int sex) {
    if (const auto *entry = choice(table, selected); entry && entry->at("Sex") == sex)
        return selected;
    for (const auto &entry : table)
        if (entry.at("Sex") == sex)
            return entry.at("Id");
    throw std::runtime_error("Character appearance catalog has no compatible model");
}
} // namespace

CharacterAppearance character_appearance(const Json &c, const Json &creation) {
    int role = c.value("Role", 3001001), face = c.value("Face", 3101001);
    const auto *selected_face = choice(creation.at("Faces"), face);
    const auto *selected_role = choice(creation.at("Roles"), role);
    int sex = selected_face   ? selected_face->at("Sex").get<int>()
              : selected_role ? selected_role->at("Sex").get<int>()
                              : 0;
    return {compatible(creation.at("Roles"), role, sex), compatible(creation.at("Faces"), face, sex),
            compatible(creation.at("Bodies"), c.value("Body", 3401001), sex)};
}

bool normalize_character_appearance(Json &c, const Json &creation) {
    const auto look = character_appearance(c, creation);
    bool changed =
        c.value("Role", 0) != look.role || c.value("Face", 0) != look.face || c.value("Body", 0) != look.body;
    c["Role"] = look.role;
    c["Face"] = look.face;
    c["Body"] = look.body;
    return changed;
}

bool female_character(const Json &c) {
    // Native 3001001.ini uses man/mainman; 3001002.ini uses woman/mainwoman.
    return c.value("Role", 3001001) == 3001002;
}
} // namespace vco::game
