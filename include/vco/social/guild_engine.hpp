#pragma once
#include "vco/common.hpp"
#include <optional>
namespace vco::social {
struct GuildResult {
    bool handled = false;
    int fee = 0;
    bool consume_founding = false;
    Json messages = Json::array(); // Character names, resolved to current sessions only after durable commit.
};
class GuildEngine {
    Json &document_;
    const Json &contracts_, &context_;
    GuildResult result_;
    std::string name() const;
    Json *find(const std::string &name);
    Json *of(const std::string &name);
    Json *member(Json &guild, const std::string &name);
    Json *require(int duty, const std::string &denied);
    static Json *entry(Json &rows, const std::string &name, const std::string &field = "Name");
    std::string department(const Json &guild, const std::string &name) const;
    int limit(const Json &guild) const;
    bool valid_name(const std::string &name) const;
    std::string text(const std::string &value) const;
    Json snapshot(const std::string &name) const;
    void say(const std::string &text);
    void notify(const std::string &name, const std::string &text);
    void tell(const Json &guild, const std::string &text);
    void withdraw(const std::string &name);
    void remove_member(Json &guild, const std::string &name, const std::string &notice);
    void create(const std::string &name, int flag, const std::string &tenet);
    void apply(const std::string &name);
    void decide(const std::string &name, bool accept);
    void expel(const std::string &name);
    void quit();
    void dismiss();
    void tenet(const std::string &value);
    void close_apply(bool closed);
    void duty(const std::string &name, int value);
    void contribution(const std::string &name, int amount);
    void apply_department(const std::string &name, const std::string &explanation);
    void decide_department(const std::string &name, const std::string &applicant, bool accept);
    void set_department(const std::string &name, const std::string &department);
    void close_department(const std::string &name);
    void relate(int command, const std::string &name);

  public:
    GuildEngine(Json &document, const Json &contracts, const Json &context)
        : document_(document), contracts_(contracts), context_(context) {}
    GuildResult execute(const std::vector<std::string> &words);
    std::string founding_obstacle() const;
    static std::string duty_name(int duty);
};
} // namespace vco::social
