#pragma once
#include "actor_storage_fixture.hpp"
#include "game_fixture.hpp"
#include "vco/game/world.hpp"
struct PlayerPairFixture {
    vco::game::Data data{game_fixture_settings()};
    ActorStorageFixture storage;
    std::shared_ptr<vco::game::Player> first, second;
    PlayerPairFixture() {
        first = make("TransferFixtureA", 5001);
        second = make("TransferFixtureB", 5002);
    }
    ~PlayerPairFixture() {
        data.world->leave(first->session);
        data.world->leave(second->session);
    }
    std::shared_ptr<vco::game::Player> make(const std::string &name, int object) {
        using namespace vco;
        using namespace vco::game;
        auto c = data.character_defaults;
        c["Name"] = name;
        c["Scene"] = 1024999;
        c["Position"] = {0, 0, 0};
        c["Money"] = 1000;
        c["RulesVersion"] = 1;
        c["Items"] = {{"1", {{"Name", "IDName00003637"}, {"Photo", 140101}, {"Amount", 5}, {"Cost", 0}}}};
        c["Bags"] = {{"1",
                      {{"1",
                        {{"Name", "IDName00000346"},
                         {"Photo", 210002},
                         {"Amount", 1},
                         {"Cost", 0},
                         {"WearLoss", 23}}}}}};
        c["LearnedSkills"] = {{"SKILL_SWORD", 1}};
        c["Prologue"] = {{"Step", "Completed"}};
        auto p = std::make_shared<Player>(data, name);
        p->account = name;
        p->object = object;
        p->document = {{"Characters", Json::array({c})}};
        p->begin();
        data.world->join(p);
        storage.attach(p);
        return p;
    }
    void open() {
        first->request_trade(second);
        second->request_trade(first);
        if (!first->trading() || !second->trading())
            throw std::runtime_error("Expected original mutual trade consent");
    }
    void confirm() {
        first->ready_trade(true);
        second->ready_trade(true);
        first->confirm_trade();
        second->confirm_trade();
        storage.tick();
        storage.acknowledge();
    }
};
