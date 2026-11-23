#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
} // namespace
void economy_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = game_fixture_settings();
    Data data(config);
    auto record = data.character_defaults;
    record["Name"] = "CppNobility";
    const auto official = data.npc(108);
    record["Scene"] = official->at("Scene");
    record["Position"] = {official->at("X"), official->at("Y"), official->at("Z")};
    record["Money"] = 100000000;
    Player p(data, "economy-fixture");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.talk(108);
    p.apply_nobility();
    check(p.character()["Rank"] == 0 && p.character()["Money"] == 100000000,
          "Rank requires source reputation");
    p.character()["Reputation"] = 50;
    p.apply_nobility();
    check(p.character()["Rank"] == 0, "Rank requires source amity");
    p.character()["Amity"] = 12;
    p.character()["Money"] = 199;
    p.apply_nobility();
    check(p.character()["Rank"] == 0, "Rank requires complete source application fee");
    p.character()["Money"] = 100000000;
    p.character()["Reputation"] = 2147483647;
    p.character()["Amity"] = 1000;
    auto &rules = data.rules["Nobility"];
    std::int64_t balance = 100000000;
    for (int rank = 1; rank <= int(rules["Titles"].size()); ++rank) {
        p.show_nobility(108);
        p.apply_nobility();
        auto fourth = std::int64_t(rank) * rank * rank * rank;
        balance -= rules["FeeFactor"].get<int>() * fourth;
        check(p.character()["Rank"] == rank && p.properties["Rank"] == rank &&
                  p.character()["Money"] == balance,
              "Each original noble rank charges exact fourth-power fee");
        check(p.character()["Titles"].back() == rules["Titles"][rank - 1],
              "Noble title retained in native TitleList");
    }
    auto complete = p.character();
    p.apply_nobility();
    check(p.character() == complete, "Highest rank has no extra fee or duplicate title");
    p.grant_title(rules["Titles"][0]);
    check(p.character() == complete, "Shared title grant is idempotent");
    std::string accented;
    for (int i = 0; i < 35; ++i)
        accented += "á";
    p.command({"SetTitle", accented});
    check(protocol::latin1(p.character()["Title"]).size() == 30 &&
              protocol::latin1(p.character()["Title"]).find('?') == std::string::npos,
          "Native Latin1 title limit preserves accented characters without splitting UTF8");
    auto cap = data.rules["Economy"]["SilverCap"].get<int>();
    const auto bank = data.npc(101);
    p.enter_scene(bank->at("Scene"), Vec3{bank->at("X"), bank->at("Y"), bank->at("Z")});
    p.talk(101);
    p.character()["Bank"] = cap - 5;
    p.character()["Money"] = 100;
    p.inventory_command({"DepositMoney", "20"});
    check(p.character()["Bank"] == cap && p.character()["Money"] == 95,
          "Source bank deposit accepts only remaining vault capacity");
    p.character()["Bank"] = 5;
    p.character()["Money"] = cap - 1;
    p.inventory_command({"EncashMoney", "10"});
    check(p.character()["Bank"] == 5 && p.character()["Money"] == cap - 1,
          "Withdrawal over bank funds is refused before money-cap clamping");
    p.inventory_command({"EncashMoney", "5"});
    check(p.character()["Bank"] == 4 && p.character()["Money"] == cap,
          "Valid withdrawal clamps to carried silver limit");
    auto saved = restart_database(p.document);
    Player reload(data, "economy-reload");
    reload.document = saved;
    reload.begin();
    check(reload.properties["Rank"] == rules["Titles"].size() &&
              reload.character()["Titles"] == p.character()["Titles"] && reload.character()["Money"] == cap &&
              reload.character()["Bank"] == 4,
          "Rank, all titles and capped bank transfer survive reconnect");
    std::cout << "PASS source nobility requirements, all ranks and title reuse, exact bank caps and durable "
                 "reconnect\n";
}
