#pragma once
#include "actor_storage_fixture.hpp"
#include "vco/game/account_directory.hpp"
inline std::shared_ptr<vco::game::AccountDirectory> fixture_directory(vco::game::Data &data,
                                                                      ActorStorageFixture &fixture) {
    return std::make_shared<vco::game::AccountDirectory>(data, [&fixture](vco::Json command, auto complete) {
        try {
            complete(fixture.repository->apply(command));
        } catch (const std::exception &error) {
            complete(vco::Json{{"ok", false}, {"error", error.what()}});
        }
    });
}
