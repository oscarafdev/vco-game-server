#pragma once
#include "vco/game/account_actor.hpp"
#include "vco/game/data.hpp"
#include <deque>
#include <functional>
#include <map>
namespace vco::game {
class AccountDirectory : public std::enable_shared_from_this<AccountDirectory> {
  public:
    using Reply = std::function<void(Json)>;
    using Request = std::function<void(Json, Reply)>;
    using Resolved = CharactersResolved;
    AccountDirectory(Data &data, Request request, Request remote = {})
        : data_(data), request_(std::move(request)), remote_(std::move(remote)) {}
    void resolve(std::vector<std::string> names, Resolved complete);
    void tick();
    void shutdown();
    bool idle();

  private:
    struct Lookup {
        std::vector<std::string> names;
        std::vector<CharacterAddress> targets;
        Resolved complete;
        std::size_t index = 0;
    };
    Data &data_;
    Request request_;
    Request remote_;
    std::deque<std::shared_ptr<Lookup>> pending_;
    std::map<std::string, std::weak_ptr<AccountActor>> leased_;
    bool working_ = false, closing_ = false;
    std::size_t releasing_ = 0;
    void start();
    void next(std::shared_ptr<Lookup> lookup);
    void finish(std::shared_ptr<Lookup> lookup, std::string error = {});
    void address(std::shared_ptr<Lookup> lookup, const std::shared_ptr<AccountActor> &actor);
    void release(const std::string &account, const std::string &owner);
    void resolve_remote(std::shared_ptr<Lookup> lookup, const std::string &account);
    void release_remote(Json descriptor, Json notifications);
};
} // namespace vco::game
