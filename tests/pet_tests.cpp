#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void pet_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    const Json *vendor = nullptr;
    for (auto &npc : data.npcs)
        for (auto &option : npc["Options"])
            if (option["Action"] == "Pet") {
                vendor = &npc;
                break;
            }
    check(vendor, "Original pet NPC exists");
    auto record = data.character_defaults;
    record["Name"] = "CppPet";
    record["Scene"] = (*vendor)["Scene"];
    record["Position"] = {(*vendor)["X"], (*vendor)["Y"], (*vendor)["Z"]};
    Player p(data, "pet");
    p.object = 1001;
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.talk((*vendor)["Id"]);
    p.pet_menu((*vendor)["Id"]);
    auto &pet = p.character()["Pet"];
    check(pet == data.pet_rules["Defaults"], "Original pet menu grants exactly the configured reference pet");
    p.pet_menu((*vendor)["Id"]);
    check(pet["Level"] == 1 && pet["Experience"] == 0, "Reopening the menu does not replace pet progress");
    check(!p.click_pet(p.pet_object()), "Resting pet has no clickable world object");
    p.toggle_pet();
    check(pet["Out"] && p.click_pet(p.pet_object()), "Called pet exposes the original native pet window");
    p.rename_pet("ÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁ");
    check(pet["Name"] == "ÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁ", "Pet naming clips at sixteen original Latin1 characters");
    p.gain_pet_experience(49);
    check(pet["Level"] == 1 && pet["Experience"] == 49,
          "Pet retains experience below its original threshold");
    p.gain_pet_experience(1);
    check(pet["Level"] == 2 && pet["Experience"] == 0,
          "Original fifty-times-level threshold upgrades exactly once");
    p.toggle_pet();
    p.gain_pet_experience(50);
    check(pet["Level"] == 2 && pet["Experience"] == 0, "Resting pets do not gain kill experience");
    p.toggle_pet();
    const Json *crab = nullptr;
    for (auto &monster : data.monsters)
        if (monster["Name"] == "Crab") {
            crab = &monster;
            break;
        }
    check(crab, "Original land combat fixture exists");
    p.enter_scene((*crab)["Scene"], Vec3{(*crab)["X"], (*crab)["Y"], (*crab)["Z"]});
    p.motion = {(*crab)["X"].get<float>() + 100, (*crab)["Z"], (*crab)["X"].get<float>() + 100, (*crab)["Z"],
                4};
    auto &monster = data.world->monster(*crab);
    int hp = monster.hp;
    p.combat_target = (*crab)["Id"];
    p.command_pet("Pet_Attack");
    check(monster.hp == hp, "Pet attack uses the same validated skill-target reach");
    p.motion = {(*crab)["X"], (*crab)["Z"], (*crab)["X"], (*crab)["Z"], 4};
    for (int strike = 0; strike < 32 && !monster.dead; ++strike)
        p.command_pet("Pet_Attack");
    check(monster.dead && pet["Experience"] == 10,
          "Pet combat routes the original monster death through one kill reward and ten pet experience");
    p.command_pet("Pet_Follow");
    p.checkpoint();
    Player restored(data, "pet-restored");
    restored.object = 1002;
    restored.document = restart_database(p.document);
    restored.begin();
    check(restored.character()["Pet"] == pet,
          "Pet identity, name, active flag, level and experience survive SQLite restart");
    restored.output.clear();
    restored.enter_scene(data.prologue["BattleScene"]);
    restored.open_pet_window();
    auto forbidden = protocol::script("OpenPetWnd", restored.pet_object());
    check(std::find(restored.output.begin(), restored.output.end(), forbidden) == restored.output.end(),
          "The pet window remains below deck at sea as in the source");
    std::cout << "PASS source pet grant/call/window/name, original experience and target reach, kill rewards "
                 "and durable reconnect\n";
}
