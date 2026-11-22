#include "actor_storage_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
} // namespace
void stall_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    std::vector<std::shared_ptr<Player>> players;
    for (int i = 0; i < 3; ++i) {
        auto p = std::make_shared<Player>(data, "stall-" + std::to_string(i));
        auto record = data.character_defaults;
        record["Name"] = p->session;
        record["Money"] = 1000;
        record["Scene"] = 1024002;
        record["Position"] = {0, 0, 0};
        p->account = p->session;
        p->object = 1000 + i;
        p->document = {{"Characters", Json::array({record})}};
        p->begin();
        p->motion = {0, 0, 0, 0, 4};
        data.world->join(p);
        players.push_back(p);
    }
    auto owner = players[0], buyer = players[1], visitor = players[2];
    auto &stock = owner->character()["Items"]["1"];
    auto name = stock["Name"].get<std::string>();
    int original = stock["Amount"];
    stock["InstanceId"] = "preserved-stall-piece";
    stock["WearLoss"] = 7;
    ActorStorageFixture fixture;
    for (auto &p : players)
        fixture.attach(p);
    owner->start_stall(20, "");
    check(!owner->stall.open, "Repair service alone cannot bypass source listing requirement");
    owner->stall_sell(1, 1, 1, 30);
    check(owner->stall.entries.empty(), "Original stall refuses equipment tab");
    owner->stall_sell(3, 1, original + 1, 30);
    check(owner->stall.entries.empty(), "Cannot list more than real stock");
    owner->stall_sell(3, 1, original, 30);
    check(owner->stall.entries.size() == 1, "Item tab gets one listing");
    owner->start_stall(20, "Materiales de prueba");
    check(owner->stall.open && owner->properties["SelectState"] == 21,
          "Stall publishes original player indicator");
    owner->stall_sell(3, 1, 1, 999);
    check(owner->stall.entries.at(1).price == 30, "Open vending locks its configured price");
    owner->move_to({{10, 10}});
    check(owner->motion.destination_x == 0 && owner->motion.destination_z == 0,
          "Original stall blocks walking");
    buyer->interact(owner->object);
    visitor->open_booth(owner);
    check(buyer->stall.browsing.lock() == owner, "Original player click opens booth");
    buyer->buy_from_stall(1, 2);
    check(buyer->transaction_pending && owner->transaction_pending && buyer->character()["Money"] == 1000,
          "Stall queues both accounts before debit");
    owner->busy = true;
    fixture.tick();
    check(fixture.acknowledgements.empty(), "Stall waits for owner checkpoint");
    owner->busy = false;
    visitor->output.clear();
    fixture.tick();
    check(owner->character()["Money"] == 1060 && buyer->character()["Money"] == 940 &&
              owner->stall.entries.at(1).done == 2,
          "Whole item and money transfer prepared together");
    check(visitor->output.empty() && owner->stall.entries.at(1).published_done == 0,
          "Third-party booth cannot publish before durable acknowledgement");
    auto projected = owner->stall_properties(owner->stall.entries.at(1), 1);
    check(projected["AmountStall"] == 0, "New visitors also see committed progress until acknowledgement");
    fixture.acknowledge();
    check(!visitor->output.empty() && owner->stall.entries.at(1).published_done == 2,
          "Durable result updates every visitor exactly after commit");
    Items bought(data, buyer->character());
    check(bought.owned_in(3, name) == original + 2, "Buyer receives original stack count");
    auto &buyerbag = buyer->character()["Items"];
    auto found = std::find_if(buyerbag.begin(), buyerbag.end(),
                              [](auto &item) { return item.value("WearLoss", 0) == 7; });
    check(found != buyerbag.end() && !(*found)["InstanceId"].get<std::string>().empty() &&
              (*found)["InstanceId"] != "preserved-stall-piece" &&
              owner->character()["Items"]["1"]["InstanceId"] == "preserved-stall-piece",
          "Source partial clone retains wear and gives split stack a distinct identity");
    fixture.reopen();
    check(fixture.load(owner->account)["document"] == owner->document &&
              fixture.load(buyer->account)["document"] == buyer->document,
          "Both stall inventories and balances survive SQLite restart");
    buyer->motion = {100, 100, 100, 100, 4};
    buyer->buy_from_stall(1, 1);
    check(buyer->stall.browsing.expired() && !buyer->transaction_pending, "Remote buyer cannot purchase");
    buyer->motion = {0, 0, 0, 0, 4};
    owner->stop_stall();
    check(visitor->stall.browsing.expired() && owner->stall.entries.at(1).amount == original - 2 &&
              owner->stall.entries.at(1).done == 0,
          "Close removes visitor view and normalizes remaining stock");
    owner->remove_stall_entry(1);
    owner->check_stall_buy(2, name);
    owner->stall_buy(2, 2, 15);
    check(owner->stall.entries.at(2).buying && owner->stall.entries.at(2).price == 15,
          "Check and configure original purchase listing");
    owner->start_stall(20, "Compra");
    buyer->open_booth(owner);
    auto before = buyer->character()["Money"].get<int>();
    buyer->sell_to_stall(3, 1, 200);
    fixture.tick();
    fixture.acknowledge();
    check(owner->stall.entries.at(2).done == 2 && buyer->character()["Money"] == before + 30,
          "Wanted listing clamps sale to remaining demand");
    auto &sword = buyer->character()["Bags"]["1"]["1"];
    sword["WearLoss"] = 9;
    auto identity = sword["InstanceId"];
    before = buyer->character()["Money"];
    auto owner_before = owner->character()["Money"].get<int>();
    buyer->repair_equipment(16, 1, 1);
    fixture.tick();
    check(sword["WearLoss"] == 0 && sword["InstanceId"] == identity &&
              buyer->character()["Money"] == before - 20 && owner->character()["Money"] == owner_before + 20,
          "Stall repair retains piece and atomically credits real owner");
    fixture.acknowledge();
    fixture.reopen();
    check(fixture.load(buyer->account)["document"]["Characters"][0]["Bags"]["1"]["1"]["WearLoss"] == 0,
          "Repair survives reconnect");
    buyer->repair_equipment(16, 1, 1);
    fixture.tick();
    check(fixture.acknowledgements.empty() && buyer->character()["Money"] == before - 20,
          "Already repaired item cannot be charged twice");
    data.world->leave(owner->session);
    check(buyer->stall.browsing.expired(), "Owner leaving closes all booths");
    check(article_key("  ÍTEM\003 Prueba\t") == article_key("ítemprueba"),
          "Article lookup matches source Latin1 accent, separator and whitespace normalization");
    std::cout << "PASS source stall listings, purchase/sale, durable two-account acknowledgement, spectator "
                 "privacy, repair, range and restart\n";
}
