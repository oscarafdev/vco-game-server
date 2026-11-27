#include "vco/game/data.hpp"
#include "vco/storage/repository.hpp"
#include <cstdio>
namespace {
void check(bool condition, const char *description) {
    if (!condition)
        throw std::runtime_error(description);
}
} // namespace
void protocol_parity();
void client_profile_tests();
void bbo_tutorial_tests();
void bbo_navigation_tests();
void quest_tracking_tests();
void bbo_profession_quests_tests();
void native_ini_tests();
void character_appearance_tests();
void creation_metadata_tests();
void navigation_tests();
void gameplay_tests();
void progress_tests();
void travel_tests();
void voyage_tests();
void combat_tests();
void interaction_tests();
void naval_tests();
void rpc_tests();
void fleet_tests();
void repair_tests();
void tutorial_tests();
void storage_tests();
void storage_service_tests();
void actor_transaction_tests();
void trade_tests();
void inventory_services_tests();
void pet_tests();
void stall_tests();
void ocean_map_tests();
void economy_tests();
void account_directory_tests();
void mail_tests();
void social_tests();
void social_service_tests();
void money_transfer_tests();
void lease_handoff_tests();
void actor_host_tests();
void guild_tests();
void guild_service_tests();
void login_identity_tests();
void login_migration_tests();
void auth_service_tests();
void shortcut_tests();
void scene_metadata_tests();
void mining_tests();
void quest_journal_tests();
void starter_regression_tests();
void resource_object_tests();
void naval_outcome_tests();
void hide_delivery_tests();
void quest_marker_tests();
void quest_handin_tests();
void quest_validation_tests();
void animation_tests();
void skill_tutor_tests();
void npc_service_tests();
void bbo_shop_tests();
void bank_tests();
void protocol_diagnostics_tests();
void native_dialogue_tests();
void naval_tutorial_tests();
void walk_mesh_tests();
void movement_tests();
void monster_movement_tests();
void forging_tests();
void resource_cycle_tests();
void land_interaction_tests();
void prologue_tests();
void naval_checkpoint_tests();
void travel_gate_tests();
void sea_travel_tests();
void equipment_regression_tests();
void transfer_failure_tests();
void session_handoff_tests();
void social_handoff_tests();
void zone_owner_tests();
void zone_routes_tests();
void player_transfer_tests();
void entity_ids_tests();
void zone_transfer_tests();
void gateway_routing_tests();
void cross_zone_accounts_tests();
void interest_index_tests();
void tick_metrics_tests();
void storage_rejection_tests();
void write_batch_tests();
void command_permissions_tests();
void command_permissions_wire_tests();
void password_tests();
void password_auth_tests();
void login_verifier_queue_tests();
int main() {
    using namespace vco;
    using namespace vco::protocol;
    try {
        password_tests();
        password_auth_tests();
        login_verifier_queue_tests();
        command_permissions_tests();
        command_permissions_wire_tests();
        character_appearance_tests();
        creation_metadata_tests();
        protocol_parity();
        client_profile_tests();
        bbo_tutorial_tests();
        bbo_navigation_tests();
        quest_tracking_tests();
        bbo_profession_quests_tests();
        native_ini_tests();
        navigation_tests();
        gameplay_tests();
        progress_tests();
        travel_tests();
        voyage_tests();
        combat_tests();
        interaction_tests();
        naval_tests();
        rpc_tests();
        fleet_tests();
        repair_tests();
        tutorial_tests();
        storage_tests();
        storage_service_tests();
        actor_transaction_tests();
        trade_tests();
        inventory_services_tests();
        pet_tests();
        stall_tests();
        ocean_map_tests();
        economy_tests();
        account_directory_tests();
        mail_tests();
        social_tests();
        social_service_tests();
        money_transfer_tests();
        lease_handoff_tests();
        actor_host_tests();
        guild_tests();
        guild_service_tests();
        login_identity_tests();
        login_migration_tests();
        auth_service_tests();
        shortcut_tests();
        scene_metadata_tests();
        mining_tests();
        quest_journal_tests();
        starter_regression_tests();
        resource_object_tests();
        naval_outcome_tests();
        hide_delivery_tests();
        quest_marker_tests();
        quest_handin_tests();
        quest_validation_tests();
        animation_tests();
        skill_tutor_tests();
        npc_service_tests();
        bbo_shop_tests();
        bank_tests();
        protocol_diagnostics_tests();
        native_dialogue_tests();
        naval_tutorial_tests();
        walk_mesh_tests();
        movement_tests();
        monster_movement_tests();
        forging_tests();
        resource_cycle_tests();
        land_interaction_tests();
        prologue_tests();
        naval_checkpoint_tests();
        travel_gate_tests();
        sea_travel_tests();
        equipment_regression_tests();
        transfer_failure_tests();
        session_handoff_tests();
        social_handoff_tests();
        zone_owner_tests();
        zone_routes_tests();
        player_transfer_tests();
        entity_ids_tests();
        zone_transfer_tests();
        gateway_routing_tests();
        cross_zone_accounts_tests();
        interest_index_tests();
        tick_metrics_tests();
        storage_rejection_tests();
        write_batch_tests();
        Bytes original{0, 0xee, 0, 0xee, 0xee, 0x32, 0};
        auto framed = frame(original);
        for (std::size_t split = 0; split <= framed.size(); ++split) {
            Deframer deframer;
            auto first = deframer.feed(std::span(framed).first(split));
            auto second = deframer.feed(std::span(framed).subspan(split));
            first.insert(first.end(), second.begin(), second.end());
            check(first.size() == 1 && first[0] == original, "Framing must survive every TCP split");
        }
        Writer writer;
        writer.u16(65535).u32(0x80000000).f32(-61.3f).short_string("Tu salud está al máximo.");
        Reader reader(writer.data);
        check(reader.u16() == 65535 && reader.u32() == 0x80000000 && reader.f32() == -61.3f,
              "Wire numeric types");
        auto count = reader.u8();
        check(utf8(reader.take(count)) == "Tu salud está al máximo.", "Latin1 notification accents");
        bool truncated = false;
        try {
            reader.u32();
        } catch (const std::out_of_range &) {
            truncated = true;
        }
        check(truncated, "Truncated input must fail closed");
        for (const std::string name : {"vcotest", "PROQA", "sixteen_123456789long", "a-b.c"}) {
            Writer packet(0);
            packet.raw(encode_identity(name)).zeros(52);
            auto decoded = decode_identity(packet.data);
            auto expected = name;
            std::transform(expected.begin(), expected.end(), expected.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            check(decoded == expected, "Native DES identity must decode all 32 bytes");
        }
        check(handshake().size() == 66 && verify_picture().size() == 5130,
              "Handshake and beta verification picture layout");
        Json config = {{"World", {{"StartMoney", 1000}}}, {"ResourcePath", "tests/fixtures/resource"}};
        game::Data data(config);
        Json character = {{"Name", "CppFixture"},
                          {"Body", 3401001},
                          {"Money", 6543},
                          {"Skills", Json::array({Json{{"Id", 0}, {"Level", 19}}})},
                          {"LearnedSkills", {{"SKILL_SWORD", 6}}},
                          {"CustomField", {{"retain", true}}}};
        check(data.initialize(character), "First migration must seed missing state");
        auto first = character;
        check(!data.initialize(character) && character == first, "Starter migration must be idempotent");
        check(data.skill(character, "SKILL_SWORD") == 6 && character["Money"] == 6543 &&
                  character["CustomField"]["retain"] == true,
              "Migration must preserve earned and unknown data");
        for (auto &bag : character["Bags"])
            for (auto &item : bag)
                if (data.catalog[item["Name"].get<std::string>()].value("DFGMax", 0) > 0)
                    check(item.contains("InstanceId") && item["WearLoss"] == 0,
                          "Equipment durability belongs to each instance");
        auto database = std::filesystem::temp_directory_path() / ("vco-test-" + game::uuid() + ".sqlite");
        {
            storage::Repository repository(database);
            Json claim = {{"op", "claim"}, {"account", "login:qa"}, {"owner", "actor1"}};
            check(repository.apply(claim)["ok"] == true, "First actor claims account");
            claim["owner"] = "actor2";
            check(repository.apply(claim)["ok"] == false, "Two actors cannot own an account");
            Json document = {{"Characters", Json::array({character})}};
            Json command = {{"op", "commit"}, {"account", "login:qa"}, {"owner", "actor1"},
                            {"revision", 0},  {"document", document},  {"commandId", "command1"}};
            check(repository.apply(command)["revision"] == 1, "Durable revision");
            check(repository.apply(command)["duplicate"] == true, "Retry must not apply a command twice");
            command["commandId"] = "command2";
            bool stale = false;
            try {
                repository.apply(command);
            } catch (const std::runtime_error &) {
                stale = true;
            }
            check(stale, "Stale actor cannot overwrite progress");
            auto loaded = repository.apply({{"op", "load"}, {"account", "login:qa"}});
            check(loaded["document"] == document, "Unknown fields and equipment must round-trip exactly");
        }
        {
            storage::Repository reopened(database);
            check(reopened.apply({{"op", "load"}, {"account", "login:qa"}})["revision"] == 1,
                  "State must survive database restart");
        }
        std::filesystem::remove(database);
        std::filesystem::remove(database.string() + "-wal");
        std::filesystem::remove(database.string() + "-shm");
        std::cout << "PASS framing, numeric wire types, Latin1, beta identity, starter migration, equipment "
                     "identity, durable revisions, duplicate rejection and database restart\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
