#include "zone_cluster_fixture.hpp"
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void zone_transfer_tests() {
    using namespace vco;
    using namespace vco::protocol;
    if (!std::getenv("VCO_RESOURCE_PATH"))
        return;
    ZoneClusterFixture f;
    auto source = f.zone(false), destination = f.zone(true);
    auto db = f.db, from = f.connect(f.west_port), to = f.connect(f.east_port);
    auto record = read_json("data/contracts/character-defaults.json");
    record["Name"] = "ZoneTransferFixture";
    record["Money"] = 654;
    record["Scene"] = 1024002;
    record["Position"] = {45.4f, 5.09f, -16.2f};
    record["Prologue"] = {{"Step", "Completed"}};
    const std::string account = "login:zone-transfer", sid = "stable-transfer-session";
    check(f.request(db, {{"op", "claim"}, {"account", account}, {"owner", sid}})["ok"],
          "Login owns transfer fixture");
    check(f.request(db, {{"op", "commit"},
                         {"account", account},
                         {"owner", sid},
                         {"revision", 0},
                         {"document", {{"Characters", Json::array({record})}}},
                         {"commandId", "seed"}})["ok"],
          "Durable source fixture");
    std::vector<Json> events;
    from->notification = [&](Json event) { events.push_back(std::move(event)); };
    check(f.request(from,
                    {{"op", "join"}, {"session", sid}, {"enter", {{"account", account}, {"slot", 0}}}})["ok"],
          "Source accepts login");
    auto original = source->actors.at(sid).player;
    auto bags = original->character()["Bags"], items = original->character()["Items"];
    original->set("HP", 22);
    original->set("SP", 31);
    original->heal_pool = 23;
    original->sp_pool = 17;
    original->last_second = game::Clock::now() + std::chrono::seconds(30);
    original->cooling[1] = game::Clock::now() + std::chrono::seconds(30);
    original->talking = 42001;
    auto packet = [&](auto client, const std::string &text) {
        return f.request(
            client,
            {{"op", "packet"}, {"session", sid}, {"body", Json::binary(Writer(0x0b).cstring(text).data)}});
    };
    check(packet(from, "/go 1032002")["ok"] && packet(from, "/money 777")["ok"],
          "Ordered commands accepted before migration barrier");
    auto migrated = [&] {
        return std::find_if(events.begin(), events.end(),
                            [](auto &event) { return event.contains("migrate"); });
    };
    f.wait_until([&] { return migrated() != events.end(); });
    auto transfer = migrated()->at("migrate");
    auto saved = f.request(db, {{"op", "load"}, {"account", account}});
    check(saved["document"]["Characters"][0]["Scene"] == 1032002 &&
              saved["document"]["Characters"][0]["Money"] == 654,
          "Destination intent is durable while later source commands remain frozen");
    check(original->scene == 1024002 && original->leaving,
          "Source cannot simulate destination before ownership transfer");
    check(!f.request(from, {{"op", "detach-transfer"}, {"session", sid}, {"id", "forged"}})["ok"].get<bool>(),
          "Wrong migration identity refused");
    auto detached = f.request(from, {{"op", "detach-transfer"}, {"session", sid}, {"id", transfer["id"]}});
    auto repeated = f.request(from, {{"op", "detach-transfer"}, {"session", sid}, {"id", transfer["id"]}});
    detached.erase("reply");
    repeated.erase("reply");
    check(detached == repeated && detached["ok"] && detached["commands"].size() == 1,
          "Detach retry returns the same unapplied input queue");
    int close = -1, leave = -1, index = 0;
    for (auto &packet : detached["packets"]) {
        auto body = bytes(packet);
        auto op = Reader(body).u16();
        if (op == 4)
            leave = index;
        if (body == protocol::script("CloseMenu"))
            close = index;
        ++index;
    }
    check(close >= 0 && leave > close,
          "Native NPC close is buffered and delivered before leaving the old scene");
    check(packet(from, "/money 888").value("resubmit", false),
          "Post-barrier source input must be retried at the destination");
    auto joined = f.request(to, {{"op", "join"}, {"session", sid}, {"enter", transfer["enter"]}});
    check(joined.value("ok", false), "Destination fences source writer and accepts social ticket");
    auto current = destination->actors.at(sid).player;
    check(current->scene == 1032002 && current->properties["HP"] == 22 && current->properties["SP"] == 31 &&
              current->heal_pool == 23 && current->sp_pool == 17,
          "Live cross-zone handoff preserves health, spirit and pending healing");
    check(current->object != original->object && current->object < (1u << 24) && current->session == sid,
          "Different zones use disjoint float-exact public IDs while preserving transport identity");
    check(current->character()["Bags"] == bags && current->character()["Items"] == items &&
              current->cooling.at(1) > game::Clock::now(),
          "Equipment GUIDs and consumable cooldown are preserved across process state reconstruction");
    check(!f.request(db, {{"op", "renew"}, {"account", account}, {"owner", original->lease_owner()}})["ok"]
               .get<bool>(),
          "Source cannot renew the transferred writer lease");
    for (auto &body : joined["packets"]) {
        auto packet = bytes(body);
        auto op = Reader(packet).u16();
        check(op != 9 && op != 0x0b && op != 0x22,
              "Scene handoff does not redefine global client interface state");
    }
    for (auto &command : detached["commands"])
        check(f.request(to, {{"op", "packet"}, {"session", sid}, {"body", command}})["ok"],
              "Gateway forwards pending commands in order");
    check(f.request(from, {{"op", "complete-transfer"}, {"session", sid}, {"id", transfer["id"]}})["ok"],
          "Source retires only after confirmed destination entry");
    f.wait_until([&] { return !source->actors.contains(sid); });
    f.wait_until([&] {
        return f.request(db, {{"op", "load"}, {"account", account}})["document"]["Characters"][0]["Money"] ==
               777;
    });
    check(packet(to, "/money 888")["ok"], "Destination remains active after old social actor retires");
    f.wait_until([&] { return current->character()["Money"] == 888 && !current->busy; });
    check(f.request(to, {{"op", "leave"}, {"session", sid}})["ok"], "Destination leaves cleanly");
    f.wait_until([&] {
        return f.request(db, {{"op", "claim"}, {"account", account}, {"owner", "reconnect"}})
            .value("ok", false);
    });
    auto redirected = f.request(
        from, {{"op", "join"}, {"session", "reconnect"}, {"enter", {{"account", account}, {"slot", 0}}}});
    check(redirected.value("redirect", std::string{}) == "zone-east",
          "Reconnect discovers original scene ownership before publishing any source scene");
    check(f.request(to, {{"op", "join"}, {"session", "reconnect"}, {"enter", redirected["enter"]}})["ok"],
          "Redirected reconnect transfers login ownership to the correct zone");
    check(destination->actors.at("reconnect").player->character()["Money"] == 888,
          "Queued commands and destination scene survive durable reconnection");
    f.request(to, {{"op", "leave"}, {"session", "reconnect"}});
    f.stop_zones();
    from.reset();
    to.reset();
    db.reset();
    source.reset();
    destination.reset();
    std::cout
        << "PASS real two-zone TCP migration: durable destination, fenced ownership, social handoff, native "
           "packet order, queued commands, health/cooldowns/IDs, reconnect redirect and shutdown\n";
}
