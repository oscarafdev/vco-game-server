#include "vco/protocol/packets.hpp"
#include "vco/social/guild_engine.hpp"
#include <algorithm>
namespace vco::social {
void GuildEngine::apply_department(const std::string &wanted, const std::string &explanation) {
    auto guild = require(0, "");
    if (!guild)
        return;
    auto self = member(*guild, name());
    if (!valid_name(wanted) || wanted == "-") {
        say("A department name has 1 to " + std::to_string(contracts_.at("NameLength").get<int>()) +
            " characters and no spaces.");
        return;
    }
    if (!department(*guild, wanted).empty()) {
        say("The department " + wanted + " already exists.");
        return;
    }
    if (guild->at("Departments").size() >= contracts_.at("DepartmentLimit").get<std::size_t>()) {
        say("The guild cannot have more departments.");
        return;
    }
    if (self->at("Department") != "") {
        say("You already belong to the department " + self->at("Department").get<std::string>() + ".");
        return;
    }
    auto &requests = guild->at("DepartmentRequests");
    for (auto it = requests.begin(); it != requests.end();)
        if (protocol::equal_text(it->at("Applicant"), name()))
            it = requests.erase(it);
        else
            ++it;
    auto request = contracts_.at("DepartmentRequest");
    request["Name"] = wanted;
    request["Applicant"] = name();
    request["Explanation"] = text(explanation);
    requests.push_back(std::move(request));
    say("Your application for the department " + wanted + " was submitted to the guild leaders.");
}
void GuildEngine::decide_department(const std::string &wanted, const std::string &applicant, bool accept) {
    auto guild = require(3, "Only the leader and vice leaders decide on departments.");
    if (!guild)
        return;
    auto &requests = guild->at("DepartmentRequests");
    auto found = std::find_if(requests.begin(), requests.end(), [&](auto &value) {
        return protocol::equal_text(value.at("Name"), wanted) &&
               protocol::equal_text(value.at("Applicant"), applicant);
    });
    if (found == requests.end()) {
        say("That department application is no longer open.");
        return;
    }
    auto request = *found;
    requests.erase(found);
    auto self = member(*guild, request.at("Applicant"));
    auto title = request.at("Name").get<std::string>();
    if (!accept || !self || !department(*guild, title).empty() ||
        guild->at("Departments").size() >= contracts_.at("DepartmentLimit").get<std::size_t>()) {
        notify(request.at("Applicant"), "Your application for the department " + title + " was declined.");
        say("The application for the department " + title + " was declined.");
        return;
    }
    guild->at("Departments").push_back(title);
    self->at("Department") = title;
    if (self->at("Duty").get<int>() < 2)
        self->at("Duty") = 2;
    tell(*guild,
         "The department " + title + " was founded under " + self->at("Name").get<std::string>() + ".");
}
void GuildEngine::set_department(const std::string &wanted, const std::string &department_name) {
    auto guild = require(2, "Only directors and guild leaders assign departments.");
    if (!guild)
        return;
    auto target = member(*guild, wanted), self = member(*guild, name());
    if (!target) {
        say(wanted + " is not a member of your guild.");
        return;
    }
    std::string desired;
    if (!department_name.empty() && department_name != "-") {
        desired = department(*guild, department_name);
        if (desired.empty()) {
            say("The guild has no department named " + department_name + ".");
            return;
        }
    }
    auto own = self->at("Department").get<std::string>(),
         previous = target->at("Department").get<std::string>();
    bool local = !own.empty() && (desired.empty() || protocol::equal_text(desired, own)) &&
                 (previous.empty() || protocol::equal_text(previous, own));
    if (self->at("Duty").get<int>() < 3 && !local) {
        say("A director can only move members into or out of the own department.");
        return;
    }
    if (target != self && target->at("Duty").get<int>() >= self->at("Duty").get<int>()) {
        say("You cannot reassign a " + duty_name(target->at("Duty")) + ".");
        return;
    }
    if (previous == desired)
        return;
    target->at("Department") = desired;
    notify(target->at("Name"), desired.empty() ? "You were removed from your department."
                                               : "You were assigned to the department " + desired + ".");
}
void GuildEngine::close_department(const std::string &wanted) {
    auto guild = require(2, "Only directors and guild leaders repeal departments.");
    if (!guild)
        return;
    auto self = member(*guild, name());
    auto title = department(*guild, wanted);
    if (title.empty()) {
        say("The guild has no department named " + wanted + ".");
        return;
    }
    if (self->at("Duty").get<int>() < 3 && !protocol::equal_text(self->at("Department"), title)) {
        say("A director can only repeal the own department.");
        return;
    }
    auto &departments = guild->at("Departments");
    departments.erase(std::find(departments.begin(), departments.end(), Json(title)));
    for (auto &value : guild->at("Members"))
        if (protocol::equal_text(value.at("Department"), title)) {
            value.at("Department") = "";
            if (value.at("Duty") == 2)
                value.at("Duty") = 0;
        }
    tell(*guild, "The department " + title + " was repealed.");
}
} // namespace vco::social
