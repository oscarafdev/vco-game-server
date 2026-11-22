#include "actor_storage_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void trade_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    auto left = std::make_shared<Player>(data, "trade-L"), right = std::make_shared<Player>(data, "trade-R");
    int id = 1000;
    for (auto &p : std::vector{left, right}) {
        auto record = data.character_defaults;
        record["Name"] = p->session;
        record["Money"] = 1000;
        record["Scene"] = 1024002;
        record["Position"] = {0, 0, 0};
        p->account = p->session;
        p->object = ++id;
        p->document = {{"Characters", Json::array({record})}};
        p->begin();
        p->motion = {0, 0, 0, 0, 4};
        data.world->join(p);
    }
    auto &piece = left->character()["Bags"]["1"]["1"];
    piece["WearLoss"] = 7;
    auto physical = piece["InstanceId"];
    ActorStorageFixture fixture;
    fixture.attach(left);
    fixture.attach(right);
    auto open = [&] {
        left->request_trade(right);
        right->request_trade(left);
        check(left->trading() && right->trading(), "Mutual original trade requests open both native views");
    };
    auto confirm = [&] {
        left->ready_trade(true);
        right->ready_trade(true);
        left->confirm_trade();
        right->confirm_trade();
    };
    open();
    left->offer_trade_item(1, 1, 1);
    right->offer_trade_item(3, 1, 2);
    left->offer_trade_money(100);
    right->offer_trade_money(20);
    left->ready_trade(true);
    left->offer_trade_money(500);
    check(left->trade.money == 100, "Confirmed offer cannot be changed until unticked");
    left->confirm_trade();
    check(!left->trade.confirmed && !left->transaction_pending,
          "One checkbox cannot bypass mutual confirmation");
    right->ready_trade(true);
    left->confirm_trade();
    check(!left->transaction_pending, "First OK does not consume anything");
    right->confirm_trade();
    check(left->transaction_pending && right->transaction_pending && left->character()["Money"] == 1000,
          "Second OK queues the atomic operation without early debit");
    right->busy = true;
    fixture.tick();
    check(fixture.acknowledgements.empty() && left->character()["Money"] == 1000,
          "Trade waits for an existing recipient save");
    right->busy = false;
    fixture.tick();
    check(fixture.published == 0 && left->busy && right->busy && left->character()["Money"] == 920 &&
              right->character()["Money"] == 1080,
          "Both debit and credit remain unannounced until storage acknowledgement");
    auto &bag = right->character()["Bags"]["1"];
    auto transferred = std::find_if(bag.begin(), bag.end(), [&](const Json &item) {
        return item.value("InstanceId", std::string{}) == physical.get<std::string>();
    });
    check(transferred != bag.end() && (*transferred)["WearLoss"] == 7,
          "Trade preserves the exact worn physical sword rather than creating a fresh one");
    check(left->character()["Items"]["1"]["Amount"] == 7 && right->character()["Items"]["1"]["Amount"] == 3,
          "Stack withdrawal and receiving are validated against each source bag slot");
    right->confirm_trade();
    fixture.acknowledge();
    check(fixture.published == 2 && !left->trading() && !right->trading() && !left->busy && !right->busy,
          "Durable acknowledgement closes and publishes both sides once");
    fixture.reopen();
    auto saved_left = fixture.load(left->account), saved_right = fixture.load(right->account);
    check(saved_left["document"] == left->document && saved_right["document"] == right->document,
          "Both complete inventories, damage and balances survive SQLite restart");
    open();
    left->offer_trade_item(1, 2, 1);
    left->character()["Bags"]["1"]["2"]["InstanceId"] = uuid();
    confirm();
    fixture.tick();
    check(!left->transaction_pending && !left->trade.ready && !right->trade.ready &&
              left->character()["Money"] == 920,
          "Replacing an offered physical item invalidates confirmations before any debit");
    left->cancel_trade();
    open();
    left->motion = {1000, 1000, 1000, 1000, 4};
    confirm();
    fixture.tick();
    check(!left->transaction_pending && left->trading() && !left->trade.ready,
          "Original trade range is rechecked at completion");
    left->motion = {0, 0, 0, 0, 4};
    left->cancel_trade();
    for (auto &p : std::vector{left, right}) {
        Items items(data, p->character());
        items.slots(1) = Json::object();
        for (int slot = 1; slot <= 18; ++slot)
            items.slots(1)[std::to_string(slot)] = {
                {"Name", "IDName00000342"}, {"Photo", 210001}, {"Amount", 1}, {"Cost", 0},
                {"InstanceId", uuid()},     {"WearLoss", slot}};
    }
    open();
    left->offer_trade_item(1, 1, 1);
    right->offer_trade_item(1, 1, 1);
    confirm();
    fixture.tick();
    fixture.acknowledge();
    check(!left->trading() && !right->trading() && left->character()["Bags"]["1"].size() == 18 &&
              right->character()["Bags"]["1"].size() == 18,
          "Two full equipment bags can swap using the exact slots freed by their outgoing offers");
    open();
    data.world->leave(right->session);
    check(!left->trading() && !right->trading(), "Leaving the world closes the partner's trade view");
    std::cout << "PASS original mutual trade UI, immutable confirmed offers, physical identities, exact "
                 "capacity, range revalidation and atomic durable reconnect\n";
}
