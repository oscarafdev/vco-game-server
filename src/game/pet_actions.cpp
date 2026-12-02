#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
void Player::gain_pet_experience(int amount) {
    auto &pet = character()["Pet"];
    if (pet.is_null() || !pet.value("Out", false))
        return;
    int experience = pet.value("Experience", 0) + amount, level = pet.value("Level", 1);
    while (experience >= 50 * level) {
        experience -= 50 * level;
        ++level;
        send(protocol::system_message(
            pet["Name"].get<std::string>() + " has reached level " + std::to_string(level) + "!", 3));
    }
    pet["Experience"] = experience;
    pet["Level"] = level;
    dirty = true;
    if (!sea)
        send(data.packets.properties(pet_object(), pet_properties(pet)));
}
void Player::command_pet(const std::string &order) {
    auto &pet = character()["Pet"];
    if (pet.is_null() || !pet.value("Out", false)) {
        send(protocol::system_message(data.text("pet.notWithYou", "Your pet is not with you.")));
        return;
    }
    if (order == "Pet_Attack") {
        auto target = skill_target();
        if (!target) {
            send(protocol::system_message(
                data.text("combat.noEnemyInReach", "There is no enemy within reach.")));
            return;
        }
        auto &state = data.world->monster(*target);
        send(protocol::place(pet_object(), (*target)["X"].get<float>() + 1.f, (*target)["Y"], (*target)["Z"],
                             (*target)["X"].get<float>() + 1.f, (*target)["Z"]));
        send(protocol::play_action(pet_object(), data.action("307", 80), true));
        data.world->provoke(*target, *this);
        wound(*target, state,
              damage(data, 4 + 3 * pet["Level"].get<int>(),
                     reduced((*target)["Defence"], state.weakened_by("DF"))),
              0xff8000);
    } else if (order == "Pet_Follow") {
        auto at = motion.now();
        send(protocol::place(pet_object(), at.x + 1.5f, height, at.z + 1.5f, at.x + 1.5f, at.z + 1.5f));
    } else if (order == "Pet_Stop")
        send(protocol::system_message(pet["Name"].get<std::string>() + " stays where it is."));
    else
        send(protocol::system_message(
            data.text("pet.unknownOrder", "Your pet does not understand that order.")));
}
} // namespace vco::game
