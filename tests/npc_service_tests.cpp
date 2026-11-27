#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
void visit(vco::game::Player &player, int id) {
    const auto npc = player.data.npc(id);
    player.enter_scene(npc->at("Scene"), vco::game::Vec3{npc->at("X"), npc->at("Y"), npc->at("Z")});
    player.talk(id);
    player.checkpoint();
}
} // namespace

void bbo_shop_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = game_fixture_settings();
    config["ClientProtocol"] = "bbo";
    if (const auto *resources = std::getenv("VCO_BBO_RESOURCE_PATH"))
        config["ResourcePath"] = resources;
    Data data(config);
    Player player(data, "bbo-shop");
    auto record = data.character_defaults;
    record["Name"] = "BboShopFixture";
    record["Money"] = 10000;
    player.document = {{"Characters", Json::array({record})}};
    player.begin();

    constexpr int alchemist = 105;
    constexpr int shelf = 17;
    constexpr int stock_slot = 5;
    constexpr int inventory = 3;
    visit(player, alchemist);
    player.output.clear();
    player.handle(protocol::Writer(9).u32(alchemist).u32(0).u16(1).data);
    const auto open = protocol::Writer(0x1c).u8(shelf).u8(0).u16(18).data;
    const auto open_buyback = protocol::Writer(0x1c).u8(ShopBuyback::view).u8(0).u16(ShopBuyback::capacity).data;
    check(!player.output.empty() && player.output.front() == protocol::script("CloseMenu") &&
              std::find(player.output.begin(), player.output.end(), open) != player.output.end() &&
              std::find(player.output.begin(), player.output.end(), open_buyback) != player.output.end() &&
              std::none_of(player.output.begin(), player.output.end(),
                           [](const Bytes &packet) {
                               return packet.size() >= 2 && packet[0] == 0x16 && packet[1] == 0;
                           }) &&
              player.talking == alchemist,
          "BBO shop hides its NPC dialogue before opening stock and retains the merchant binding");

    // Alchemist stock slot 5 is absent from the starter inventory.
    const auto offer = player.shop.at(std::to_string(shelf)).at(std::to_string(stock_slot));
    const auto name = offer.at("Name").get<std::string>();
    const auto cost = offer.at("Cost").get<int>();
    const auto sale = player.sale_price(name);
    const auto send = [&](const std::string &command) {
        player.handle(protocol::Writer(0x0b).cstring(command).data);
    };
    Items items(data, player.character());
    const int initial_count = items.owned(name);
    const int initial_money = player.character().at("Money");
    const auto buy = "Buy " + std::to_string(shelf) + " " + std::to_string(stock_slot);
    send(buy + " 2");
    check(items.owned(name) == initial_count + 2 &&
              player.character().at("Money") == initial_money - 2 * cost,
          "BBO NPC catalogue remains usable for purchases at its offered price");
    const auto &bag = items.slots(inventory);
    const auto slot =
        std::find_if(bag.begin(), bag.end(), [&](const Json &item) { return item.at("Name") == name; });
    check(slot != bag.end() && slot.value().at("Amount") == 2,
          "Alchemist goods arrive as a two-unit stack in the character inventory");
    const auto sell = "Sell " + std::to_string(shelf) + " " + std::to_string(inventory) + " " + slot.key();
    const auto stacked = player.character();
    send(sell + " 0");
    check(player.character() == stacked, "BBO's single-item quantity does not sell a stack");
    send(sell + " 1");
    check(items.owned(name) == initial_count + 1 &&
              player.character().at("Money") == initial_money - 2 * cost + sale,
          "Selling one unit updates both inventory and silver");
    send(sell + " 0");
    check(items.owned(name) == initial_count &&
              player.character().at("Money") == initial_money - 2 * cost + 2 * sale,
          "BBO's single-item popup sells exactly one unit");
    const auto sold = player.character();
    send(sell + " 0");
    check(player.character() == sold, "Repeating a single-item sale cannot credit a sold slot again");

    player.close_menu();
    visit(player, alchemist);
    player.handle(protocol::Writer(9).u32(alchemist).u32(0).u16(1).data);
    const auto buyback = "Buy " + std::to_string(ShopBuyback::view) + " 1 1";
    const auto select_buyback = "Select " + std::to_string(ShopBuyback::view) + " 0 1";
    send(buyback);
    check(player.character() == sold, "Reopening the panel invalidates previous confirmation state");
    player.output.clear();
    send(select_buyback);
    const auto buyback_offer = protocol::script("BuyInfo " + std::to_string(ShopBuyback::view) + " 1 " +
                                                std::to_string(sale) + " 1");
    check(std::find(player.output.begin(), player.output.end(), buyback_offer) != player.output.end(),
          "BBO history survives closing the panel and offers the actual sale price");
    send(buyback);
    check(items.owned(name) == initial_count + 1 &&
              player.character().at("Money") == initial_money - 2 * cost + sale,
          "Buying back restores the sold item and debits its sale price");
    const auto redeemed = player.character();
    send(buyback);
    check(player.character() == redeemed, "Replaying a buyback cannot charge the next shifted entry");
    send(select_buyback);
    send(buyback);
    check(items.owned(name) == initial_count + 2 && player.character().at("Money") == initial_money - 2 * cost,
          "The next entry can be bought back after opening its own confirmation");

    player.checkpoint();
    const auto saved = player.character();
    Player reconnected(data, "bbo-shop-reconnect");
    reconnected.document = restart_database(player.document);
    reconnected.begin();
    check(reconnected.character() == saved && reconnected.shop_buyback.entries.empty(),
          "BBO purchases persist across SQLite reopen and the history belongs to the old session");
    player.close_menu();
    send(buy + " 1");
    check(player.character() == saved, "Closing the merchant invalidates its offers");
    std::cout << "PASS BBO shop panel ordering, purchase, sale, buyback, authorization and persistence\n";
}

void npc_service_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    Player player(data, "npc-services");
    auto record = data.character_defaults;
    record["Name"] = "NpcServices";
    record["Money"] = 1000000;
    record["Bank"] = 500;
    record["Reputation"] = 1000000;
    record["Amity"] = 1000;
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    visit(player, 100);
    const auto before = player.character();
    int guild_requests = 0;
    player.guild_action = [&](Json) { ++guild_requests; };
    for (int option : {1, 2, 4, 5, 6, 9, 10, 11, 12, 13, 14, 15, 90, 91, 120, 121, 124, 125,
                       128, 139, 140, 200, 201, 240, 241, 242, 243, 244, 245, 250})
        player.choose_option(100, option);
    player.inventory_command({"DepositMoney", "100"});
    player.inventory_command({"EncashMoney", "100"});
    player.pet_menu(100);
    player.open_warehouse(100);
    player.apply_nobility();
    player.guild_founding = true;
    player.command({"CreateCons", "Unauthorized", "0", "No"});
    player.open_yard();
    player.open_dock();
    player.ship_market();
    player.open_rebuild(100);
    player.open_dye(100);
    player.buy_fleet_supply(0);
    check(player.character() == before && guild_requests == 0 && player.shop.empty() &&
              !player.warehouse_open && !player.fleet_views.dock_open && !player.fleet_views.rebuild_open,
          "A nearby tutor cannot provide bank, warehouse, pet, mail, nobility, guild or shipyard services");
    player.warehouse_open = true; // A stale client window is not authorization.
    player.warehouse_deposit(1, 1, 1);
    player.warehouse_take(1, 1);
    player.expand_warehouse();
    check(player.character() == before, "Stale warehouse window cannot debit or transfer at another NPC");
    player.close_warehouse();
    player.checkpoint();
    Player reconnect(data, "npc-services-reconnect");
    reconnect.document = restart_database(player.document);
    reconnect.begin();
    check(reconnect.character() == before, "Rejected NPC services preserve complete SQLite character state");

    visit(player, 101);
    player.inventory_command({"DepositMoney", "100"});
    check(player.character()["Money"] == 999900 && player.character()["Bank"] == 600,
          "Configured bank accepts original deposit without changing the total balance");
    player.inventory_command({"EncashMoney", "40"});
    check(player.character()["Money"] == 999940 && player.character()["Bank"] == 560,
          "Configured bank accepts the native withdrawal command");
    visit(player, 121);
    player.open_yard();
    player.ship_market();
    player.open_dock();
    player.open_rebuild(121);
    player.open_dye(121);
    const auto at_yard = player.character();
    player.motion = {100, 100, 100, 100, 4};
    player.buy_ship(1, true, "TooFar");
    player.change_ship(1);
    player.rebuild_ship(1);
    player.fleet_dye(true, "0");
    player.buy_fleet_supply(0);
    check(player.character() == at_yard && !player.fleet_views.dock_open && player.shop.empty(),
          "Moving away invalidates naval panels before purchase, switch, rebuild, dye or supply debits");
    visit(player, 101);
    player.close_menu();
    const auto unbound = player.character();
    player.inventory_command({"DepositMoney", "100"});
    player.inventory_command({"EncashMoney", "100"});
    check(player.character() == unbound, "Bank transfers require a current bound interaction");
    std::cout << "PASS configured NPC service authorization, stale panels, native bank transfers and SQLite reconnect\n";
}
