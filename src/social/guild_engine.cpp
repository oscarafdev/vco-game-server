#include "vco/social/guild_engine.hpp"
#include "vco/protocol/packets.hpp"
#include <algorithm>
namespace vco::social {
std::string GuildEngine::name() const {
    return context_.at("Profile").at("Name");
}
Json *GuildEngine::entry(Json &rows, const std::string &name, const std::string &field) {
    for (auto &row : rows)
        if (protocol::equal_text(row.at(field), name))
            return &row;
    return nullptr;
}
Json *GuildEngine::find(const std::string &name) {
    return entry(document_.at("Guilds"), name);
}
Json *GuildEngine::member(Json &guild, const std::string &name) {
    return entry(guild.at("Members"), name);
}
Json *GuildEngine::of(const std::string &name) {
    for (auto &guild : document_.at("Guilds"))
        if (member(guild, name))
            return &guild;
    return nullptr;
}
Json *GuildEngine::require(int duty, const std::string &denied) {
    auto guild = of(name());
    if (!guild) {
        say("You are not in a guild.");
        return nullptr;
    }
    if (member(*guild, name())->at("Duty").get<int>() >= duty)
        return guild;
    say(denied);
    return nullptr;
}
std::string GuildEngine::department(const Json &guild, const std::string &name) const {
    for (auto &value : guild.at("Departments"))
        if (protocol::equal_text(value, name))
            return value;
    return {};
}
int GuildEngine::limit(const Json &guild) const {
    return std::max(1, contracts_.at("Rules").at("MemberLimit").get<int>()) *
           std::max(1, guild.at("Level").get<int>());
}
bool GuildEngine::valid_name(const std::string &name) const {
    auto encoded = protocol::latin1(name);
    return !encoded.empty() && encoded.size() <= contracts_.at("NameLength").get<std::size_t>() &&
           std::none_of(encoded.begin(), encoded.end(),
                        [](unsigned char c) { return c <= ' ' || c == '%' || c == 0x7f; }) &&
           protocol::utf8(
               std::span(reinterpret_cast<const std::uint8_t *>(encoded.data()), encoded.size())) == name;
}
std::string GuildEngine::text(const std::string &value) const {
    return protocol::truncate_latin1(protocol::trim_text(protocol::ui_line(value)),
                                     contracts_.at("TenetLength"));
}
Json GuildEngine::snapshot(const std::string &name) const {
    auto value = contracts_.at("Member");
    value["Name"] = name;
    auto &profiles = context_.at("Online");
    for (auto &[key, profile] : profiles.items())
        if (protocol::equal_text(key, name)) {
            value["Name"] = profile.at("Name");
            value["Photo"] = profile.at("Photo");
            value["Nationality"] = profile.at("Country");
            value["Title"] = profile.at("Title");
            value["SkillLevel"] = profile.at("Skills");
            break;
        }
    return value;
}
void GuildEngine::notify(const std::string &name, const std::string &text) {
    result_.messages.push_back({{"Name", name}, {"Text", text}});
}
void GuildEngine::say(const std::string &text) {
    notify(name(), text);
}
void GuildEngine::tell(const Json &guild, const std::string &text) {
    for (auto &value : guild.at("Members"))
        notify(value.at("Name"), text);
}
void GuildEngine::withdraw(const std::string &name) {
    for (auto &guild : document_.at("Guilds")) {
        auto &applicants = guild.at("Applicants");
        for (auto it = applicants.begin(); it != applicants.end();)
            if (protocol::equal_text(it->at("Name"), name))
                it = applicants.erase(it);
            else
                ++it;
    }
}
std::string GuildEngine::duty_name(int duty) {
    static const std::vector<std::string> names{"member", "executive officer", "director", "vice leader",
                                                "leader"};
    return names.at(std::clamp(duty, 0, 4));
}
std::string GuildEngine::founding_obstacle() const {
    auto &rules = contracts_.at("Rules");
    int level = rules.at("FounderSkillLevel"), fee = rules.at("CreationFee");
    if (context_.at("HighestSkill").get<int>() < level)
        return "To found a guild one of your skills must reach Level " + std::to_string(level) + ".";
    if (context_.at("Money").get<int>() < fee)
        return "Founding a guild costs " + std::to_string(fee) + " silver coins. You carry only " +
               std::to_string(context_.at("Money").get<int>()) + ".";
    int required = rules.at("Supporters");
    if (!rules.at("RequireSupporters").get<bool>() || required <= 0)
        return {};
    int supporters = 0;
    for (auto &candidate : context_.at("Supporters")) {
        bool joined = false;
        for (auto &guild : document_.at("Guilds"))
            for (auto &value : guild.at("Members"))
                if (protocol::equal_text(value.at("Name"), candidate))
                    joined = true;
        if (!joined && !protocol::equal_text(candidate, name()))
            ++supporters;
    }
    if (!context_.at("TeamLeader").get<bool>() || supporters < required)
        return "Form a team with " + std::to_string(required) +
               " supporters who belong to no guild, and come to me as its leader.";
    return {};
}
} // namespace vco::social
