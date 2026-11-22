#include "vco/protocol/packets.hpp"
#include "vco/social/guild_engine.hpp"
#include <algorithm>
namespace vco::social {
void GuildEngine::create(const std::string &wanted, int flag, const std::string &tenet) {
    if (!context_.at("Founding").get<bool>()) {
        say("Guilds are founded at a guild official.");
        return;
    }
    if (of(name())) {
        say("You already belong to a guild.");
        return;
    }
    if (!valid_name(wanted)) {
        say("A guild name has 1 to " + std::to_string(contracts_.at("NameLength").get<int>()) +
            " characters and no spaces.");
        return;
    }
    if (find(wanted)) {
        say("A guild named " + wanted + " already exists.");
        return;
    }
    auto obstacle = founding_obstacle();
    if (!obstacle.empty()) {
        say(obstacle);
        return;
    }
    withdraw(name());
    auto founder = snapshot(name());
    founder["Duty"] = 4;
    founder["Contribution"] = contracts_.at("FounderContribution");
    auto guild = contracts_.at("Defaults");
    guild["Name"] = wanted;
    guild["Flag"] = std::clamp(flag, 0, contracts_.at("LastFlag").get<int>());
    guild["Tenet"] = text(tenet);
    guild["Fund"] = contracts_.at("Rules").at("CreationFee");
    guild["Members"].push_back(std::move(founder));
    document_.at("Guilds").push_back(std::move(guild));
    result_.fee = contracts_.at("Rules").at("CreationFee");
    result_.consume_founding = true;
    say("You founded the guild " + wanted + " for " + std::to_string(result_.fee) + " silver coins.");
}
void GuildEngine::apply(const std::string &wanted) {
    if (auto own = of(name())) {
        say("You already belong to the guild " + own->at("Name").get<std::string>() + ".");
        return;
    }
    auto guild = find(wanted);
    if (!guild) {
        say("There is no guild named " + wanted + ".");
        return;
    }
    auto title = guild->at("Name").get<std::string>();
    if (guild->at("ApplyClosed").get<bool>()) {
        say(title + " does not accept applications at the moment.");
        return;
    }
    if (entry(guild->at("Applicants"), name())) {
        say("You have already applied to " + title + ".");
        return;
    }
    if (guild->at("Members").size() >= std::size_t(limit(*guild)) ||
        guild->at("Applicants").size() >= contracts_.at("ApplicantLimit").get<std::size_t>()) {
        say(title + " cannot take more applications.");
        return;
    }
    withdraw(name());
    guild->at("Applicants").push_back(snapshot(name()));
    for (auto &value : guild->at("Members"))
        if (value.at("Duty").get<int>() >= 1)
            notify(value.at("Name"), name() + " applies to join the guild.");
    say("Your application was sent to " + title + ".");
}
void GuildEngine::decide(const std::string &wanted, bool accept) {
    auto guild = require(1, "Only guild officers decide on applications.");
    if (!guild)
        return;
    auto applicant = entry(guild->at("Applicants"), wanted);
    if (!applicant) {
        say(wanted + " has no open application.");
        return;
    }
    auto value = *applicant;
    auto target = value.at("Name").get<std::string>(), title = guild->at("Name").get<std::string>();
    if (!accept) {
        auto &rows = guild->at("Applicants");
        rows.erase(std::find(rows.begin(), rows.end(), value));
        notify(target, title + " declined your application.");
        say("You declined the application of " + target + ".");
        return;
    }
    if (guild->at("Members").size() >= std::size_t(limit(*guild))) {
        say("The guild is full.");
        return;
    }
    if (of(target)) {
        auto &rows = guild->at("Applicants");
        rows.erase(std::find(rows.begin(), rows.end(), value));
        say(target + " already belongs to a guild.");
        return;
    }
    withdraw(target);
    auto current = snapshot(target);
    bool online = false;
    for (auto &[key, profile] : context_.at("Online").items()) {
        (void)profile;
        if (protocol::equal_text(key, target))
            online = true;
    }
    if (online) {
        for (auto field : {"Name", "Photo", "Nationality", "Title", "SkillLevel"})
            value[field] = current[field];
    }
    value["Duty"] = 0;
    value["Department"] = "";
    value["Contribution"] = 0;
    guild->at("Members").push_back(std::move(value));
    tell(*guild, target + " joined the guild.");
}
void GuildEngine::remove_member(Json &guild, const std::string &target, const std::string &notice) {
    auto &members = guild.at("Members");
    for (auto it = members.begin(); it != members.end();)
        if (protocol::equal_text(it->at("Name"), target))
            it = members.erase(it);
        else
            ++it;
    auto &requests = guild.at("DepartmentRequests");
    for (auto it = requests.begin(); it != requests.end();)
        if (protocol::equal_text(it->at("Applicant"), target))
            it = requests.erase(it);
        else
            ++it;
    notify(target, notice);
}
void GuildEngine::expel(const std::string &wanted) {
    auto guild = require(3, "Only the leader and vice leaders dismiss members.");
    if (!guild)
        return;
    auto target = member(*guild, wanted), self = member(*guild, name());
    if (!target) {
        say(wanted + " is not a member of your guild.");
        return;
    }
    if (target == self) {
        say("Use Exit Guild to leave the guild yourself.");
        return;
    }
    if (target->at("Duty").get<int>() >= self->at("Duty").get<int>()) {
        say("You cannot dismiss a " + duty_name(target->at("Duty")) + ".");
        return;
    }
    auto target_name = target->at("Name").get<std::string>();
    remove_member(*guild, target_name,
                  "You were dismissed from the guild " + guild->at("Name").get<std::string>() + ".");
    tell(*guild, target_name + " was dismissed from the guild.");
}
void GuildEngine::quit() {
    auto guild = require(0, "");
    if (!guild)
        return;
    if (member(*guild, name())->at("Duty") == 4) {
        if (guild->at("Members").size() > 1)
            say("The leader cannot leave while the guild has other members. Disband the guild instead.");
        else
            dismiss();
        return;
    }
    remove_member(*guild, name(), "You left the guild " + guild->at("Name").get<std::string>() + ".");
    tell(*guild, name() + " left the guild.");
}
void GuildEngine::dismiss() {
    auto guild = require(4, "Only the leader can disband the guild.");
    if (!guild)
        return;
    auto title = guild->at("Name").get<std::string>();
    tell(*guild, "The guild " + title + " has been disbanded.");
    auto &guilds = document_.at("Guilds");
    for (auto it = guilds.begin(); it != guilds.end(); ++it)
        if (&*it == guild) {
            guilds.erase(it);
            break;
        }
    for (auto &other : guilds)
        other.at("Relations").erase(title);
}
} // namespace vco::social
