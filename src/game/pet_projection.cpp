#include "vco/game/player.hpp"
namespace vco::game {
int Player::pet_object() const {
    return data.pet_rules["ObjectOffset"].get<int>() + object;
}
Json Player::pet_properties(const Json &pet) const {
    int level = pet["Level"], health = 40 + 15 * level;
    return data.packets.known(Json{{"Name", pet["Name"]},
                                   {"Model", data.pet_rules["Model"]},
                                   {"ActionSet", 0},
                                   {"CollideRadius", .5f},
                                   {"HP", health},
                                   {"MaxHP", health},
                                   {"RatioHP", 100},
                                   {"RatioSP", 100},
                                   {"Level", level},
                                   {"AT", 4 + 3 * level},
                                   {"DF", 2 + 2 * level},
                                   {"HitRatio", 75},
                                   {"DodgeRatio", 10},
                                   {"fealty", pet["Fealty"]},
                                   {"PetCurLoad", 0},
                                   {"life", -1},
                                   {"ExistTime", -1},
                                   {"PetLevel", level},
                                   {"gorge", pet["Gorge"]},
                                   {"health", pet["Health"]},
                                   {"appetency", pet["Appetency"]},
                                   {"NowExp", pet["Experience"]},
                                   {"UpgradeExp", 50 * level},
                                   {"PetTypeDesc", pet["Kind"]}});
}
void Player::show_pet() {
    auto &pet = character()["Pet"];
    if (pet.is_null() || !pet.value("Out", false) || sea)
        return;
    auto at = motion.now();
    show_object(pet_object(), 3, data.pet_rules["Model"], pet_properties(pet),
                {at.x + 1.5f, height, at.z + 1.5f});
}
void Player::open_pet_window() {
    auto &pet = character()["Pet"];
    if (pet.is_null()) {
        send(protocol::system_message(data.text("pet.none", "You do not have a pet.")));
        return;
    }
    if (sea) {
        send(protocol::system_message(data.text("pet.belowDeck", "Your pet stays below deck at sea.")));
        return;
    }
    if (!pet.value("Out", false)) {
        pet["Out"] = true;
        dirty = true;
    }
    show_pet();
    send(protocol::script("OpenPetWnd", pet_object()));
}
bool Player::click_pet(int target) {
    auto &pet = character()["Pet"];
    if (target != pet_object() || pet.is_null() || !pet.value("Out", false))
        return false;
    send(protocol::script("OpenPetWnd", pet_object()));
    return true;
}
void Player::pet_menu(int target) {
    if (target != talking || !require_npc_service("Pet"))
        return;
    auto &pet = character()["Pet"];
    if (pet.is_null()) {
        pet = data.pet_rules["Defaults"];
        dirty = true;
        send(protocol::system_message(data.text("pet.given", "You have been given a pet."), 3));
    }
    std::string name = pet["Name"];
    send(protocol::dialogue(
        target, Json::array({{0, 0,
                              name + " is level " + std::to_string(pet["Level"].get<int>()) + " and " +
                                  (pet.value("Out", false) ? "at your side" : "resting") + "."},
                             {2, 90, pet.value("Out", false) ? "Send my pet to rest" : "Call my pet"},
                             {2, 91, "Look at my pet"},
                             {2, 3, "Goodbye"}})));
}
void Player::toggle_pet() {
    auto &pet = character()["Pet"];
    if (pet.is_null())
        return;
    pet["Out"] = !pet.value("Out", false);
    dirty = true;
    if (pet["Out"].get<bool>())
        show_pet();
    else if (!sea)
        send(protocol::Writer(8).u32(pet_object()).u32(0).data);
}
void Player::rename_pet(const std::string &name) {
    auto &pet = character()["Pet"];
    if (pet.is_null() || name.empty()) {
        send(protocol::system_message(data.text("pet.noneToName", "You do not have a pet to name.")));
        return;
    }
    pet["Name"] = protocol::truncate_latin1(name, data.pet_rules["LongestName"].get<std::size_t>());
    dirty = true;
    if (pet.value("Out", false) && !sea)
        send(data.packets.properties(pet_object(), Json{{"Name", pet["Name"]}}));
    send(protocol::system_message("Your pet is now called " + pet["Name"].get<std::string>() + "."));
}
} // namespace vco::game
