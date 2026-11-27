#include "vco/game/player.hpp"
#include "vco/game/quest_rules.hpp"
#include <sstream>
namespace vco::game {
namespace {
std::string display(const Json &value) {
    if (value.is_string())
        return value.get<std::string>();
    auto text = value.dump();
    if (text.ends_with(".0"))
        text.resize(text.size() - 2);
    return text;
}
const Json &npc(Data &data, int id) {
    for (auto &entry : data.npcs)
        if (entry["Id"] == id)
            return entry;
    throw std::runtime_error("Original tutorial NPC is missing");
}
} // namespace
void Player::show_tutorial() {
    if (show_bbo_tutorial())
        return;
    if (!character()["Prologue"].is_null()) {
        show_prologue();
        return;
    }
    if (!character()["Tutorial"].is_null())
        send(protocol::system_message(tutorial_instruction(), 1));
}
void Player::tutorial_dialogue(int target) {
    if (!service_range() || target != talking || character()["Tutorial"].is_null())
        return;
    bool yard = target == data.tutorial_rules["ShipwrightId"];
    send(protocol::dialogue(target,
                            Json::array({{0, 0, tutorial_instruction()},
                                         {2, yard ? 139 : 8,
                                          yard ? data.text("shipyard.back", "Back to the shipyard")
                                               : data.text("npc.option.Quests", "Do you have work for me?")},
                                         {2, 3, data.text("npc.option.Bye", "Goodbye")}})));
}
std::string Player::tutorial_report_instruction() {
    for (auto &quest : data.quests)
        if (quest["Id"] == data.tutorial_rules["ReportQuestId"]) {
            auto &master = npc(data, quest_return_to(quest));
            for (auto &gate : data.links["Links"])
                if (gate["Scene"] == data.tutorial_rules["PortScene"] &&
                    gate["TargetScene"] == master["Scene"]) {
                    bool port = scene == data.tutorial_rules["PortScene"];
                    return data.text(port ? "tutorial.report.port" : "tutorial.report.city",
                                     port ? "Take the Athens City gate at ({3}, {4}). In the city, talk to "
                                            "{0} at ({1}, {2}) to deliver the Docker's report."
                                          : "In Athens City, talk to {0} at ({1}, {2}) to deliver the "
                                            "report. If elsewhere, return to Athens first.",
                                     {display(master["Name"]), display(master["X"]), display(master["Z"]),
                                      display(gate["X"]), display(gate["Z"])});
                }
        }
    throw std::runtime_error("Original tutorial report or gate is missing");
}
std::string Player::tutorial_instruction() {
    auto &progress = character()["Tutorial"];
    if (progress["Step"] == "Completed" && !progress["Naval"].is_null())
        return naval_tutorial_instruction();
    std::string instruction, step = progress["Step"];
    int ordinal = 0;
    if (step == "Movement")
        instruction =
            data.text("tutorial.movement",
                      "Click the ground and walk 8 units. Your coordinates appear above the minimap.");
    else if (step == "Equipment") {
        ordinal = 1;
        instruction =
            data.text("tutorial.equipment", "Open your inventory and its equipment tab. Right-click your "
                                            "sword and shirt to wear them. Already worn gear counts.");
    } else if (step == "Combat") {
        ordinal = 2;
        instruction = data.text("tutorial.combat",
                                "Defeat two Turtle in Athens Port, near (27, 10) or (10, -14). Click once to "
                                "approach and keep attacking; move to cancel. Progress: {0}/{1}.",
                                {display(progress["Kills"]), display(data.tutorial_rules["RequiredKills"])});
    } else if (step == "Docker") {
        ordinal = 3;
        instruction = data.text("tutorial.docker", "Talk to Docker on the pier at (-17, -40). Click him to "
                                                   "approach; dialogue opens when you arrive.");
    } else if (step == "AcceptTask") {
        ordinal = 4;
        instruction =
            data.text("tutorial.acceptTask", "Ask Docker for work and accept 'Report to the Ares Warrior "
                                             "Alliance'. You can read your accepted tasks in the quest log.");
    } else if (step == "Report") {
        ordinal = 5;
        instruction = tutorial_report_instruction();
    } else
        return data.text("tutorial.completed",
                         "Guide completed! Your report reward was granted by the quest. Ask the alliance "
                         "master for more work, or return to the port to prepare your first voyage.");
    return data.text("tutorial.objective", "Guide {0}/{1}: {2} Type /tutorial to read this again.",
                     {std::to_string(ordinal + 1), display(data.tutorial_rules["StepCount"]), instruction});
}
std::string Player::naval_tutorial_instruction() {
    auto &naval = character()["Tutorial"]["Naval"];
    auto &shipwright = npc(data, data.tutorial_rules["ShipwrightId"]);
    auto &docker = npc(data, data.tutorial_rules["DockerId"]);
    auto ready = voyage_readiness();
    std::string instruction, step = naval["Step"];
    int ordinal = 0;
    if (step == "Shipwright") {
        instruction = data.text(
            "naval.shipwright",
            "Return to Athens Port and talk to {0} at ({1}, {2}). Your starter ship is already yours. Repair "
            "hull/sails and hire sailors if needed. Hull {3}/{4}, sail {5}/{6}, healthy crew {7}.",
            {display(shipwright["Name"]), display(shipwright["X"]), display(shipwright["Z"]),
             display(character()["ShipHull"]), std::to_string(ship_max("Hull")),
             display(character()["ShipSail"]), std::to_string(ship_max("Sail")),
             display(character()["Sailors"])});
        if (scene != data.tutorial_rules["PortScene"])
            for (auto &exit : data.links["Links"])
                if (exit["Scene"] == scene && exit["TargetScene"] == data.tutorial_rules["PortScene"]) {
                    instruction = data.text("naval.portExit", "Take the port exit at ({0}, {1}). ",
                                            {display(exit["X"]), display(exit["Z"])}) +
                                  instruction;
                    break;
                }
    } else if (step == "Provisions") {
        ordinal = 1;
        instruction = data.text("naval.provisions",
                                "At {0} ({1}, {2}), load provisions for one day. You carry {3}/{4}; only the "
                                "missing amount is purchased, at the displayed price.",
                                {display(docker["Name"]), display(docker["X"]), display(docker["Z"]),
                                 std::to_string(ready.provisions), std::to_string(ready.required)});
    } else if (step == "Departure") {
        ordinal = 2;
        instruction = data.text("naval.departure",
                                "Ready to sail. Talk to {0} at ({1}, {2}) and choose Sail off. Hull, sails, "
                                "crew and provisions are checked before departure.",
                                {display(docker["Name"]), display(docker["X"]), display(docker["Z"])});
    } else if (step == "Sailing") {
        ordinal = 3;
        instruction =
            data.text("naval.sailing",
                      "Right-click the water to sail {0} units in Athens Offshore. Distance: {1:0}/{0}. Use "
                      "the sail controls to change speed; avoid attacking ships during this practice voyage.",
                      {display(data.tutorial_rules["NavalDistance"]),
                       std::to_string(int(std::nearbyint(naval.value("Distance", 0.f))))});
    } else if (step == "Return") {
        ordinal = 4;
        for (auto &link : data.links["Links"])
            if (link["Scene"] == training_departure()["TargetScene"] &&
                link["TargetScene"] == data.tutorial_rules["PortScene"] && link["Radius"].get<float>() > 0) {
                instruction =
                    data.text("naval.return",
                              "Return to Athens Port through the coastal landing at ({0}, {1}); sailing into "
                              "its area brings you ashore. You must return with a seaworthy ship.",
                              {display(link["X"]), display(link["Z"])});
                break;
            }
    } else
        return data.text(
            "naval.completed",
            "Naval guide completed! You prepared your ship, sailed and returned to Athens. No extra reward "
            "is granted. Keep provisions aboard and ask the Docker or alliance masters for work.");
    return data.text(
        "naval.objective", "Naval guide {0}/{1}: {2} Read again with /tutorial.",
        {std::to_string(ordinal + 1), display(data.tutorial_rules["NavalStepCount"]), instruction});
}
void Player::show_prologue() {
    if (show_bbo_tutorial())
        return;
    auto &p = character()["Prologue"];
    if (p.is_null())
        return;
    std::string step = p["Step"], instruction;
    if (step == "Captain")
        instruction = "Habla con Mystic Captain, marcado sobre la cubierta.";
    else if (step == "Ship")
        instruction = "Recoge el barco hablando con Crew, a la izquierda del capitán.";
    else if (step == "Crew")
        instruction = "Continúa hablando con Crew sobre los marineros y las provisiones.";
    else if (step == "Provisions")
        instruction = "Compra provisiones a Crew hasta reunir " + display(data.prologue["ProvisionCount"]) +
                      ". Llevas " + std::to_string(voyage_readiness().provisions) + ".";
    else if (step == "ReturnToCaptain")
        instruction = "Vuelve a Mystic Captain para preparar el armamento.";
    else if (step == "Armament")
        instruction = "Recoge los cuatro cañones de Ship Boss y compra " +
                      display(data.prologue["AmmunitionCount"]) +
                      " balas. Cada lote del almacén contiene diez.";
    else if (step == "Orders")
        instruction = "Habla con Mystic Captain y recoge su carta.";
    else if (step == "Departure")
        instruction = "Habla con Crew y elige Set sail! para comenzar la práctica naval.";
    else if (step == "Battle")
        instruction = "Puedes combatir contra el pirata o salir hacia alta mar con el botón de abandonar la "
                      "escena. No es obligatorio hundirlo.";
    else if (step == "HighSeas")
        instruction = "Navega hasta Birthplace, el puerto señalado en el mapa, en (-741, -367). Pulsa el "
                      "puerto o entra en su zona para desembarcar.";
    else if (step == "Letter")
        instruction = "Entrega la carta del capitán a Langer en el puerto de Atenas, cerca de (5, -38). "
                      "Puedes consultar el encargo en el diario.";
    if (!instruction.empty())
        send(protocol::system_message(instruction, 1));
}
} // namespace vco::game
