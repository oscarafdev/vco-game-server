#include "game_fixture.hpp"
#include "vco/game/data.hpp"
#include "vco/game/player.hpp"
#include "vco/protocol/guild_packets.hpp"
#include "vco/protocol/packets.hpp"
void protocol_parity() {
    using namespace vco;
    using namespace vco::protocol;
    Packets packets("data");
    auto fixtures = read_json("data/contracts/packet-fixtures.json");
    auto catalog = read_json("data/game/itemprops.json");
    auto creation = read_json("data/game/creation.json");
    game::Data data(game_fixture_settings());
    for (auto &fixture : fixtures) {
        std::string operation = fixture["operation"];
        auto &args = fixture["arguments"];
        Bytes actual;
        if (operation == "guild-create")
            actual = guild::show_create();
        else if (operation == "guild-all")
            actual = guild::show_all();
        else if (operation == "guild-clear")
            actual = guild::clear(args["list"]);
        else if (operation == "guild-delete")
            actual = guild::remove(args["list"], args["key"]);
        else if (operation == "guild-rows")
            actual = guild::rows(args["list"], args["rows"]).at(args["chunk"].get<std::size_t>());
        else if (operation == "guild-detail")
            actual = guild::detail(args["guild"], args["limit"]);
        else if (operation == "guild-applicants")
            actual = guild::applicants(args["names"]);
        else if (operation == "guild-department")
            actual = guild::show_department(args["applicant"], args["department"], args["explanation"]);
        else if (operation == "channel-chat")
            actual = channel_chat(args["channel"], args["sender"], args["title"], args["text"]);
        else if (operation == "whisper-echo")
            actual = whisper_echo(args["receiver"], args["text"]);
        else if (operation == "player-info")
            actual = player_info(args["name"], args["photo"], args["rank"], args["level"], args["country"]);
        else if (operation == "question-box")
            actual = question_box(args["text"], args["yes"], args["no"]);
        else if (operation == "handshake")
            actual = handshake();
        else if (operation == "verify")
            actual = verify_picture();
        else if (operation == "create-info")
            actual = create_info(creation);
        else if (operation == "characters")
            actual = character_list(args, catalog, creation);
        else if (operation == "properties")
            actual = packets.properties(1, args);
        else if (operation == "own-properties")
            actual = packets.properties(1, args, true);
        else if (operation == "property-definitions")
            actual = packets.property_definitions();
        else if (operation == "view-item")
            actual = packets.view_item(3, 2, args);
        else if (operation == "view-update")
            actual = packets.view_item(3, 2, args, true);
        else if (operation == "view-properties")
            actual = packets.view_properties(args["view"], args["properties"]);
        else if (operation == "stall-properties") {
            game::Player player(data, "oracle-stall");
            game::StallEntry entry{args["buying"], 2, "IDName00004658", 123, 17, 3, 27, 3};
            actual = packets.view_item(data.stall_rules["StallView"], 4, player.stall_properties(entry, 4));
        } else if (operation == "pet-properties") {
            game::Player player(data, "oracle-pet");
            actual = packets.properties(args["objectId"], player.pet_properties(args["pet"]));
        } else if (operation == "system")
            actual = system_message(args["text"], args["kind"]);
        else if (operation == "script")
            actual = script(args["text"], args["objectId"]);
        else if (operation == "play-action")
            actual = play_action(args["objectId"], args["action"], args["attack"]);
        else if (operation == "floating-text")
            actual = floating_text(args["objectId"], args["text"], args["color"], args["effect"], args["x"],
                                   args["y"], args["z"]);
        else if (operation == "broadside")
            actual = broadside(args["ship"], args["target"], args["side"], args["shell"], args["balls"],
                               args["x"], args["z"], args["scatter"], args["speed"], args["seed"]);
        else if (operation == "volley")
            actual = volley(args["victim"], args["shell"], args["balls"], args["fraction"], args["x"],
                            args["z"], args["text"], args["color"]);
        else if (operation == "place")
            actual = place(1, -61.3f, 15.21f, -202.1f, -65.8f, -206.f, 4, 120, 123, 10, 14);
        else if (operation == "move")
            actual = move(1, -65.8f, -206.f, 4, 123, 10, 14);
        else if (operation == "table-create")
            actual = packets.table_create(args["name"]);
        else if (operation == "table-rows")
            actual = packets.table_rows(args["name"], args["rows"]);
        else if (operation == "table-cell")
            actual = packets.table_cell(args["name"], args["row"], args["column"], args["value"]);
        else if (operation == "naval-item")
            actual = packets.view_item(
                args["view"], args["index"],
                data.naval_item(args["definition"], args["index"], args["amount"], args["cannon"],
                                args["cost"].is_null() ? std::optional<int>{}
                                                       : std::optional<int>(args["cost"].get<int>())));
        else if (operation == "ship-projection") {
            game::Player player(data, "oracle-ship");
            player.document = {{"Characters", Json::array({args["record"]})}};
            player.properties = args["properties"];
            player.scene = args["record"]["Scene"];
            player.sea = true;
            auto projected = player.ship_properties();
            if (args.contains("bag") && projected != args["bag"]) {
                std::string differences;
                for (auto it = args["bag"].begin(); it != args["bag"].end(); ++it)
                    if (!projected.contains(it.key()) || projected[it.key()] != it.value())
                        differences += it.key() + " expected=" + it.value().dump() +
                                       " actual=" + projected.value(it.key(), Json{}).dump() + "; ";
                for (auto it = projected.begin(); it != projected.end(); ++it)
                    if (!args["bag"].contains(it.key()))
                        differences += "extra:" + it.key() + "; ";
                throw std::runtime_error("Source ship projection: " + differences);
            }
            actual = packets.properties(1, projected);
        } else if (operation == "world-own-entry") {
            game::Player player(data, "oracle-entry");
            player.document = {{"Characters", Json::array({args["record"]})}};
            player.begin();
            auto found = std::find_if(player.output.begin(), player.output.end(), [](const Bytes &packet) {
                return packet.size() >= 2 && Reader(packet).u16() == 0x0b;
            });
            if (found == player.output.end())
                throw std::runtime_error("Missing initial own properties");
            actual = *found;
        } else
            throw std::runtime_error("Unknown parity fixture " + operation);
        constexpr char hex[] = "0123456789abcdef";
        std::string encoded;
        for (auto value : actual) {
            encoded += hex[value >> 4];
            encoded += hex[value & 15];
        }
        if (fixture["hex"] != encoded)
            throw std::runtime_error("Protocol reference mismatch: " + operation + " " + args.dump());
    }
    std::cout << "PASS " << fixtures.size()
              << " protocol reference fixtures (including native appearance corrections)\n";
}
