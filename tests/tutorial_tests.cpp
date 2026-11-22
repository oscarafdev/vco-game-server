#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <limits>
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void tutorial_tests() {
    using namespace vco;
    using namespace vco::game;
    auto rules = read_json("data/contracts/tutorial.json");
    auto cases = read_json("data/contracts/tutorial-fixtures.json");
    for (auto &entry : cases) {
        auto progress = entry["before"];
        auto &args = entry["arguments"];
        std::string operation = entry["operation"];
        bool changed = false;
        if (operation == "moved")
            changed = tutorial::moved(progress, args["distance"], rules);
        else if (operation == "equipped")
            changed = tutorial::equipped(progress, args["weapon"], args["clothing"]);
        else if (operation == "killed")
            changed = tutorial::killed(progress, args["scene"], args["name"], rules);
        else if (operation == "talked")
            changed = tutorial::talked(progress, args["npc"], rules);
        else if (operation == "task")
            changed = tutorial::task(progress, args["accepted"], args["completed"]);
        else if (operation == "sailed")
            changed = tutorial::sailed(progress, args["distance"], rules);
        else if (operation == "returned")
            changed = tutorial::returned(progress, args["home"], args["afloat"]);
        else {
            tutorial::Readiness ready{args["hull"], args["sails"], args["crew"], args["provisions"],
                                      args["required"]};
            if (operation == "reconcile")
                changed = tutorial::reconcile(progress, ready);
            else if (operation == "departed")
                changed = tutorial::departed(progress, args["offshore"], ready);
            else
                throw std::runtime_error("Unknown source tutorial case");
        }
        if (changed != entry["changed"] || progress != entry["after"])
            throw std::runtime_error("C# tutorial mismatch: " + entry.dump() + " actual " + progress.dump());
    }
    auto invalid = rules["Progress"];
    check(!tutorial::moved(invalid, std::numeric_limits<float>::quiet_NaN(), rules),
          "Invalid movement cannot advance the guide");
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    Player p(data, "tutorial");
    auto record = data.character_defaults;
    record["Name"] = "CppTutorial";
    record["Prologue"] = nullptr;
    record["Scene"] = rules["PortScene"];
    record["Position"] = {20, 0, 0};
    record["Money"] = 10000;
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.tutorial_scene_loaded();
    auto &progress = p.character()["Tutorial"];
    check(progress["Step"] == "Movement", "Legacy guide starts only after native scene loaded");
    auto money_before = p.character()["Money"];
    for (int i = 0; i < 3; ++i)
        p.command({"NoviceToNext", "999"});
    p.command({"ShowRewardInfo"});
    check(progress["Step"] == "Movement" && p.character()["Money"] == money_before,
          "Client hints and reward queries cannot skip guide objectives or grant currency");
    p.motion.move_to(520, 0);
    p.tick_tutorial();
    check(progress["Step"] == "Movement",
          "A distant requested destination does not count as reached movement");
    p.command({"/tp", "20", "0"});
    p.tick_tutorial();
    check(progress["Step"] == "Movement",
          "Fixture teleport resets the walking origin rather than completing movement");
    p.motion = {28, 0, 28, 0, 4};
    p.tick_tutorial();
    check(progress["Step"] == "Equipment", "Guide observes actual eight-unit displacement");
    p.inventory_command({"Select", "1", "2", "1"});
    p.inventory_command({"Select", "1", "2", "2"});
    check(progress["Step"] == "Combat", "Actual equipped starter pieces advance their observer");
    p.count_kill(1, "Crab");
    check(progress["Kills"] == 0, "Other creatures do not count as original Turtle objective");
    p.count_kill(1, "Turtle");
    check(progress["Step"] == "Combat" && progress["Kills"] == 1,
          "Partial combat objective persists without prematurely completing");
    Player partial(data, "tutorial-partial");
    partial.document = restart_database(p.document);
    partial.begin();
    partial.tutorial_scene_loaded();
    check(partial.character()["Tutorial"]["Step"] == "Combat" &&
              partial.character()["Tutorial"]["Kills"] == 1,
          "Database reconnect resumes the exact partial combat objective");
    p.count_kill(1, "Turtle");
    check(progress["Step"] == "Docker", "Two original named kills advance the guide");
    auto approach = [&](int id) {
        for (auto &npc : data.npcs)
            if (npc["Id"] == id) {
                if (p.scene != npc["Scene"]) {
                    p.enter_scene(npc["Scene"], Vec3{npc["X"], npc["Y"], npc["Z"]});
                    p.tutorial_scene_loaded();
                }
                p.motion = {npc["X"], npc["Z"], npc["X"], npc["Z"], 4};
                p.talk(id);
                return;
            }
        throw std::runtime_error("Missing fixture NPC");
    };
    approach(rules["DockerId"]);
    check(progress["Step"] == "AcceptTask", "Bound Docker conversation advances the guide");
    p.accept_quest(rules["DockerId"], rules["ReportQuestId"]);
    check(progress["Step"] == "Report", "Actual accepted report advances its observer");
    int reward = 0;
    for (auto &quest : data.quests)
        if (quest["Id"] == rules["ReportQuestId"]) {
            reward = quest["Gold"];
            approach(quest["ReturnTo"]);
            break;
        }
    check(progress["Step"] == "Completed" && p.character()["Money"] == 10000 + reward,
          "Only the existing report quest grants its reward, the guide grants none");
    auto completed_money = p.character()["Money"];
    p.command({"ShowRewardInfo"});
    p.accept_quest(rules["DockerId"], rules["ReportQuestId"]);
    check(p.character()["Money"] == completed_money && p.character()["CompletedQuests"].size() == 1,
          "Repeated reward/accept requests cannot pay or record completion twice");
    approach(rules["ShipwrightId"]);
    auto &naval = progress["Naval"];
    check(naval["Step"] == "Provisions", "Actual shipwright visit checks original seaworthy ship state");
    approach(rules["DockerId"]);
    int missing = p.missing_voyage_provisions(), money = p.character()["Money"];
    p.buy_voyage_provisions(rules["DockerId"]);
    Items items(data, p.character());
    check(items.owned_in(8, "IDName00004590") == missing &&
              p.character()["Money"] == money - missing * p.shop_price("IDName00004590") &&
              naval["Step"] == "Departure",
          "Day provisions buy exactly the missing amount at the real price and stow in cargo");
    money = p.character()["Money"];
    p.buy_voyage_provisions(rules["DockerId"]);
    check(p.character()["Money"] == money, "Repeated provision request cannot rebuy a full day");
    auto departure = p.training_departure();
    p.enter_scene(departure["TargetScene"], Vec3{departure["TargetX"], 0, departure["TargetZ"]});
    if (std::getenv("VCO_RESOURCE_PATH"))
        check(p.sea, "Original client scene metadata classifies the training offshore as sea");
    else
        p.sea = true; // Docker build lacks client assets; exercise the observer component with a sea scene.
    p.tutorial_scene_loaded();
    check(naval["Step"] == "Sailing", "Actual offshore scene begins the original naval distance observer");
    auto at = p.motion.now();
    p.motion = {at.x + 50, at.z, at.x + 50, at.z, 4};
    p.tick_tutorial();
    check(naval["Step"] == "Return" && naval["Distance"] == 50,
          "Sailing progress caps at original fifty units");
    p.checkpoint();
    Player restored(data, "tutorial-restored");
    restored.document = restart_database(p.document);
    restored.begin();
    restored.tutorial_scene_loaded();
    auto &saved = restored.character()["Tutorial"];
    check(saved["Naval"]["Step"] == "Return" && saved["Naval"]["Distance"] == 50,
          "Naval distance survives SQLite restart without an invented completion reward");
    restored.enter_scene(rules["PortScene"]);
    restored.tutorial_scene_loaded();
    check(saved["Naval"]["Step"] == "Completed" && restored.character()["Money"] == money,
          "Seaworthy return completes the existing guide without another payment");
    auto prologue = record;
    prologue["Prologue"] = {{"Step", "Captain"}};
    Player original(data, "tutorial-prologue");
    original.document = {{"Characters", Json::array({prologue})}};
    original.begin();
    original.tutorial_scene_loaded();
    check(original.character()["Tutorial"].is_null(),
          "Native prologue never starts a competing legacy guide");
    std::cout << "PASS " << cases.size()
              << " C# tutorial state cases, real gear/quest/provision hooks and durable naval progress\n";
}
