#include "actor_storage_fixture.hpp"
#include "vco/game/guild_commit.hpp"
#include "vco/social/guild_projection.hpp"
#include "vco/social/guild_service.hpp"
#include <deque>
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void guild_service_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    ActorStorageFixture fixture;
    auto state = std::make_shared<vco::social::State>(data.packets, read_json("data/contracts/social.json"));
    struct Request {
        Json command;
        std::function<void(Json)> complete;
    };
    std::deque<Request> requests;
    auto storage = [&](Json command, auto complete) {
        requests.push_back({std::move(command), std::move(complete)});
    };
    auto guilds =
        std::make_shared<vco::social::GuildService>(state, read_json("data/contracts/guild.json"), storage);
    auto pump = [&] {
        for (int i = 0; !requests.empty() && i < 128; ++i) {
            auto request = std::move(requests.front());
            requests.pop_front();
            request.complete(fixture.repository->apply_batch({request.command}).front());
        }
        check(requests.empty(), "Guild storage work drains within a bounded number of requests");
    };
    std::map<std::string, std::shared_ptr<Player>> players;
    std::map<std::string, std::vector<Json>> events;
    state->emit = [&](const std::string &sid, Json event) { events[sid].push_back(std::move(event)); };
    for (int i = 0; i < 5; ++i) {
        auto sid = std::string("guild-zone-") + std::to_string(i);
        auto player = std::make_shared<Player>(data, sid);
        auto record = data.character_defaults;
        record["Name"] = sid;
        record["Scene"] = 1024001;
        record["Position"] = {48, 23.95, -53};
        record["Money"] = i == 0 ? 100000 : 0;
        record["LearnedSkills"] = {{"SKILL_HAND", 11}};
        player->account = "login:" + sid;
        player->object = 6000 + i;
        player->document = {{"Characters", Json::array({record})}};
        player->begin();
        player->talking = 103;
        fixture.attach(player);
        state->join(sid, player->social_profile());
        guilds->joined(sid);
        players[sid] = player;
        player->guild_action = [&, sid](Json request) {
            check(guilds->handle(
                      sid, request, "peer/" + sid,
                      [&, sid](Json result) {
                          check(result.value("ok", false),
                                "Authenticated guild request is accepted by the social owner");
                          if (result.contains("actor"))
                              commit_guild_plan(
                                  players.at(sid), result, [&, sid](const std::string &owner, auto complete) {
                                      guilds->handle(sid, {{"op", "guild-finish"}, {"owner", owner}},
                                                     "peer/" + sid, std::move(complete));
                                  });
                      }),
                  "Guild service owns its native request namespace");
        };
    }
    auto founder = players.at("guild-zone-0"), recruit = players.at("guild-zone-1");
    auto apply_events = [&] {
        for (auto &[sid, updates] : events) {
            for (auto &event : updates)
                players.at(sid)->apply_social(event);
            updates.clear();
        }
    };
    auto named = [&](const std::string &sid, const std::string &guild) {
        auto &updates = events[sid];
        return std::any_of(updates.begin(), updates.end(),
                           [&](auto &event) { return event.contains("Guild") && event["Guild"] == guild; });
    };
    guilds->start();
    pump();
    guilds->tick();
    pump();
    apply_events();
    founder->guild_option(103, 201);
    apply_events();
    check(!founder->guild_founding,
          "Original guild official refuses creation without four nonguild supporters");
    for (int i = 1; i < 5; ++i) {
        auto sid = std::string("guild-zone-") + std::to_string(i);
        state->invite(founder->session, sid);
        state->answer(sid, true);
    }
    founder->guild_option(103, 201);
    apply_events();
    check(founder->guild_founding,
          "Original NPC offer grants the transient founding context only after team validation");
    founder->command({"CreateCons", "Paridad", "7", "Ley", "del", "mar"});
    // A previous world save may finish while the social reservation is in flight.
    founder->character()["Money"] = 99999;
    pump();
    fixture.tick();
    pump();
    guilds->tick();
    pump();
    check(fixture.acknowledgements.empty() && fixture.load("social:guilds")["document"]["Guilds"].empty() &&
              founder->character()["Money"] == 99999 && founder->guild_founding,
          "Wallet validation runs inside the reserved group and rejects a stale, now unaffordable creation "
          "plan");
    founder->character()["Money"] = 100000;
    founder->command({"CreateCons", "Paridad", "7", "Ley", "del", "mar"});
    pump();
    check(founder->transaction_pending && founder->character()["Money"] == 100000,
          "Receiving a guild plan reserves its wallet without early debit");
    fixture.tick();
    check(founder->character()["Money"] == 0 && !named(founder->session, "Paridad"),
          "No native guild identity is announced before the shared durable commit acknowledgement");
    fixture.acknowledge();
    check(!named(founder->session, "Paridad"),
          "A zone commit reply alone cannot publish an unrecovered social document");
    pump();
    check(named(founder->session, "Paridad"),
          "Recovered social owner publishes the confirmed native guild identity");
    apply_events();
    guilds->tick();
    pump();
    check(founder->character()["Guild"] == "Paridad" && founder->properties["ConsDuty"] == 4 &&
              !founder->guild_founding,
          "The founding fee, character membership and original leader properties agree");
    auto store = fixture.load("social:guilds")["document"];
    check(store["Guilds"][0]["Fund"] == 100000 && store["Guilds"][0]["Members"].size() == 1 &&
              recruit->character()["Guild"] == "",
          "The fee funds the guild once and supporters do not join automatically");
    auto complete = [&] {
        pump();
        fixture.tick();
        fixture.acknowledge();
        pump();
        apply_events();
        guilds->tick();
        pump();
    };
    recruit->command({"JoinCons", "Paridad"});
    complete();
    check(fixture.load("social:guilds")["document"]["Guilds"][0]["Applicants"].size() == 1,
          "A native guild application persists in the social actor");
    founder->command({"ProcessConsApply", recruit->session, "1"});
    complete();
    check(recruit->properties["ConsName"] == "Paridad" && recruit->properties["ConsDuty"] == 0,
          "Officer decision updates the other zone's player's membership from confirmed social state");
    auto chat_packet =
        protocol::channel_chat(6, founder->session, founder->social_profile()["ChatTitle"], "Equipo naval");
    founder->command({"c6", "Equipo", "naval"});
    auto received = [&](const std::string &sid, const Bytes &packet) {
        for (auto &event : events[sid])
            if (event.contains("packets"))
                for (auto &body : event["packets"])
                    if (bytes(body) == packet)
                        return true;
        return false;
    };
    check(received(founder->session, chat_packet) && received(recruit->session, chat_packet) &&
              !received("guild-zone-2", chat_packet),
          "Original guild chat reaches its members across independent zone coordinators only");
    apply_events();
    recruit->command({"c7", "Aviso"});
    check(received(recruit->session,
                   protocol::system_message("Only the leader and vice leaders post guild bulletins.")),
          "Guild bulletins retain their original leader and vice leader permission");
    apply_events();
    bool drained = false;
    guilds->shutdown([&](Json result) { drained = result["ok"]; });
    pump();
    check(drained, "Social shutdown releases its durable guild actor after fencing outstanding plans");
    fixture.reopen();
    check(fixture.load(founder->account)["document"]["Characters"][0]["Money"] == 0 &&
              fixture.load("social:guilds")["document"]["Guilds"][0]["Members"].size() == 2,
          "Real SQLite restart retains the single founding debit and accepted membership");
    guilds =
        std::make_shared<vco::social::GuildService>(state, read_json("data/contracts/guild.json"), storage);
    guilds->start();
    guilds->joined(recruit->session);
    pump();
    guilds->tick();
    pump();
    check(named(recruit->session, "Paridad"), "Social restart restores authoritative membership even if the "
                                              "avatar's derived field was not checkpointed yet");
    guilds->shutdown([](Json) {});
    pump();
    std::cout << "PASS social-owned guild creation, wallet race, atomic fee, native projections, cross-zone "
                 "membership/chat, permissions and SQLite restart\n";
}
