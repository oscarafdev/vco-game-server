#include "directory_fixture.hpp"
#include "player_pair_fixture.hpp"
#include "vco/game/items.hpp"
namespace {
using namespace vco;
using namespace vco::game;
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
int potions(Player &p) {
    return Items(p.data, p.character()).owned_in(3, "IDName00003637");
}
void mixed_trade() {
    PlayerPairFixture f;
    auto a = f.first, b = f.second;
    auto identity = a->character()["Bags"]["1"]["1"]["InstanceId"];
    a->character()["Items"]["1"]["Cost"] = 17;
    f.open();
    a->offer_trade_item(3, 1, 2);
    a->offer_trade_item(1, 1, 1);
    a->offer_trade_money(30);
    b->offer_trade_money(120);
    f.confirm();
    check(!a->trading() && !b->trading() && a->character()["Money"] == 1090 && b->character()["Money"] == 910,
          "Mutual confirmed mixed trade conserves money exactly");
    check(potions(*a) == 3 && potions(*b) == 7 && b->character()["Items"].size() == 2,
          "Different acquisition costs remain distinct with conserved quantities");
    bool cost = false, piece = false;
    for (auto &item : b->character()["Items"])
        if (item.value("Cost", 0) == 17)
            cost = item["Amount"] == 2;
    for (auto &item : b->character()["Bags"]["1"])
        if (item["InstanceId"] == identity)
            piece = item["WearLoss"] == 23;
    check(cost && piece && a->character()["Bags"]["1"].empty(),
          "Trade transfers exact worn equipment and original purchased cost");
    a->confirm_trade();
    b->confirm_trade();
    check(potions(*b) == 7 && a->character()["Money"] == 1090,
          "Final confirmation replay cannot duplicate goods or money");
    f.storage.reopen();
    check(f.storage.load(a->account)["document"] == a->document &&
              f.storage.load(b->account)["document"] == b->document,
          "Both mixed owners are durable after SQLite close/reopen");
}
void trade_failures_and_selection() {
    PlayerPairFixture f;
    auto a = f.first, b = f.second;
    f.open();
    a->offer_trade_item(3, 1, 1);
    a->ready_trade(true);
    a->confirm_trade();
    b->offer_trade_money(100);
    b->ready_trade(true);
    b->confirm_trade();
    f.storage.tick();
    f.storage.acknowledge();
    check(a->trading() && potions(*a) == 5 && !a->trade.confirmed,
          "Changed peer offer invalidates previous confirmation");
    a->cancel_trade();
    check(a->character()["Money"] == 1000 && b->character()["Money"] == 1000 && potions(*a) == 5,
          "Cancelling transfers consumes nothing");
    f.open();
    a->offer_trade_item(1, 1, 1);
    a->character()["Bags"]["1"]["1"]["WearLoss"] = 24;
    f.confirm();
    check(a->trading() && a->character()["Bags"]["1"].size() == 1,
          "Changed wear of offered piece requires new consent");
    a->cancel_trade();
    f.open();
    a->offer_trade_item(3, 1, 1);
    b->character()["Items"]["1"]["Amount"] = std::numeric_limits<int>::max();
    f.confirm();
    check(a->trading() && potions(*a) == 5 &&
              b->character()["Items"]["1"]["Amount"] == std::numeric_limits<int>::max(),
          "Recipient stack overflow preserves original source and receiver quantities");
    a->cancel_trade();
    for (int i = 1; i <= 18; ++i)
        b->character()["Items"][std::to_string(i)] = {{"Name", "FULL_" + std::to_string(i)}, {"Amount", 1}};
    f.open();
    a->offer_trade_item(3, 1, 1);
    f.confirm();
    check(a->trading() && potions(*a) == 5, "Full recipient bag cannot consume offered goods");
    a->cancel_trade();
    // Explicit packet targets stay authoritative, while an uninitialized target may use the selected player.
    a->interact(b->object);
    a->exchange_target = a->object;
    a->command({"Exchange"});
    b->request_trade(a);
    check(!a->trading(), "Explicit self player target cannot fall back to another selected player");
    a->exchange_target = std::numeric_limits<int>::max();
    a->command({"Exchange"});
    check(a->trading() && b->trading(), "Uninitialized exchange packet resolves separately selected player");
    a->cancel_trade();
    auto before = a->character()["Items"];
    a->properties["HP"] = 1;
    a->exchange_target = 1;
    f.open();
    a->command({"UseTo", "3", "1"});
    check(a->character()["Items"] == before,
          "Directed potion use during trade cannot alter offered inventory");
    a->cancel_trade();
    a->pick_to_hand(3, 1);
    a->command({"Chuck"});
    check(a->cursor.item.is_null() && a->character()["Items"] == before,
          "Cancelling cursor drag never deletes owned goods");
    f.open();
    a->offer_trade_item(3, 1, 1);
    a->travel(a->scene, {0, 0, 0});
    check(!a->trading() && !b->trading() && a->selected_player == 0 && potions(*a) == 5,
          "Scene departure cancels both trade sides and clears selected player");
}
void stall_and_mail_edges() {
    PlayerPairFixture f;
    auto a = f.first, b = f.second;
    auto identity = a->character()["Bags"]["1"]["1"]["InstanceId"];
    a->character()["Items"]["1"]["Cost"] = 12;
    a->stall_sell(3, 1, 3, 10);
    a->start_stall(0, "QA");
    b->open_booth(a);
    b->motion = {1000, 1000, 1000, 1000, 4};
    b->buy_from_stall(1, 1);
    f.storage.tick();
    f.storage.acknowledge();
    check(a->character()["Money"] == 1000 && potions(*a) == 5,
          "Remote stall purchase cannot change original price or stock");
    b->motion = {0, 0, 0, 0, 4};
    b->open_booth(a);
    b->buy_from_stall(1, 3);
    f.storage.tick();
    f.storage.acknowledge();
    bool priced = false;
    for (auto &item : b->character()["Items"])
        if (item.value("Cost", 0) == 12)
            priced = item["Amount"] == 3;
    check(a->character()["Money"] == 1030 && b->character()["Money"] == 970 && potions(*a) == 2 &&
              potions(*b) == 8 && priced,
          "Real stall purchase conserves quantity, price and acquisition cost");
    b->buy_from_stall(1, 3);
    f.storage.tick();
    f.storage.acknowledge();
    check(a->character()["Money"] == 1030 && potions(*b) == 8,
          "Sold-out listing replay cannot duplicate goods");
    a->stop_stall();
    auto directory = fixture_directory(f.data, f.storage);
    a->resolve_characters = [directory](auto names, auto complete) {
        directory->resolve(std::move(names), std::move(complete));
    };
    a->send_parcel(1, 1, 1, b->character()["Name"], "QA");
    f.storage.tick();
    f.storage.acknowledge();
    check(b->character()["Parcels"].size() == 1, "Original physical equipment parcel is pending");
    b->take_parcel(1, 99);
    check(b->character()["Parcels"].size() == 1, "Unknown parcel destination cannot discard waiting piece");
    for (int i = 1; i <= 18; ++i)
        b->character()["Bags"]["1"][std::to_string(i)] = b->product("IDName00000346", 1);
    b->take_parcel(1, 1);
    check(b->character()["Parcels"].size() == 1, "Full equipment bag preserves mailed item");
    b->character()["Bags"]["1"] = Json::object();
    b->take_parcel(1, 1);
    b->take_parcel(1, 1);
    check(b->character()["Parcels"].empty() && b->character()["Bags"]["1"].size() == 1 &&
              b->character()["Bags"]["1"]["1"]["InstanceId"] == identity &&
              b->character()["Bags"]["1"]["1"]["WearLoss"] == 23,
          "Parcel collection preserves physical state and cannot collect twice");
    auto saved = restart_database(b->document);
    check(saved["Characters"][0]["Bags"]["1"]["1"]["InstanceId"] == identity &&
              saved["Characters"][0]["Parcels"].empty(),
          "Collected parcel ownership and removed waiting reward survive database restart");
    directory->shutdown();
    check(directory->idle(), "Transfer QA leaves directory ownership clean");
}
} // namespace
void transfer_failure_tests() {
    mixed_trade();
    trade_failures_and_selection();
    stall_and_mail_edges();
    std::cout << "PASS original transfer edge cases: acquisition costs, physical state, changed consent, "
                 "overflow/full bags, native selection, directed use, cursor cancellation, scene exit, "
                 "stall/mail replay and durable ownership\n";
}
