#include "vco/social/guild_projection.hpp"
namespace vco::social {
namespace {
const Json *online(const Json &profiles, const std::string &name) {
    for (auto &[key, value] : profiles.items())
        if (protocol::equal_text(key, name))
            return &value;
    return nullptr;
}
void append(Json &event, Bytes packet) {
    event["packets"].push_back(Json::binary(std::move(packet)));
}
void rows(Json &event, int list, const Json &values) {
    append(event, protocol::guild::clear(list));
    for (auto &packet : protocol::guild::rows(list, values))
        append(event, std::move(packet));
}
} // namespace
GuildMembership guild_membership(const Json &document, const std::string &name) {
    for (auto &guild : document.at("Guilds"))
        for (auto &member : guild.at("Members"))
            if (protocol::equal_text(member.at("Name"), name))
                return {&guild, &member};
    return {};
}
const Json *guild_named(const Json &document, const std::string &name) {
    for (auto &guild : document.at("Guilds"))
        if (protocol::equal_text(guild.at("Name"), name))
            return &guild;
    return nullptr;
}
int guild_member_limit(const Json &guild, const Json &contracts) {
    return std::max(1, contracts.at("Rules").at("MemberLimit").get<int>()) *
           std::max(1, guild.at("Level").get<int>());
}
Json guild_projection(const Json &document, const Json &contracts, const Json &profiles,
                      const std::string &name, const Json *before) {
    auto membership = guild_membership(document, name);
    Json result = {{"packets", Json::array()},
                   {"Guild", ""},
                   {"properties", {{"ConsName", ""}, {"ConsFlag", 0}, {"ConsDuty", 0}, {"ConsDept", ""}}}};
    Json members = Json::array(), applicants = Json::array(), names = Json::array(),
         relations = Json::array();
    if (membership.guild) {
        auto &guild = *membership.guild, &self = *membership.member;
        result["Guild"] = guild.at("Name");
        result["properties"] = {{"ConsName", guild.at("Name")},
                                {"ConsFlag", guild.at("Flag")},
                                {"ConsDuty", self.at("Duty")},
                                {"ConsDept", self.at("Department")}};
        append(result, protocol::guild::detail(guild, guild_member_limit(guild, contracts)));
        for (auto &member : guild.at("Members"))
            members.push_back({member.at("Name"), member.at("Department"),
                               std::to_string(member.at("Duty").get<int>()),
                               online(profiles, member.at("Name")) ? "1" : "0",
                               std::to_string(member.at("Photo").get<int>()), member.at("Nationality"),
                               member.at("Title"), std::to_string(member.at("SkillLevel").get<int>()),
                               std::to_string(member.at("Contribution").get<int>())});
        if (self.at("Duty").get<int>() >= 1)
            for (auto &value : guild.at("Applicants")) {
                names.push_back(value.at("Name"));
                applicants.push_back({value.at("Name"), std::to_string(value.at("Photo").get<int>()),
                                      value.at("Nationality"), value.at("Title"),
                                      std::to_string(value.at("SkillLevel").get<int>())});
            }
        for (auto &other : document.at("Guilds"))
            if (&other != membership.guild) {
                auto key = other.at("Name").get<std::string>();
                int state =
                    guild.at("Relations").contains(key) ? guild.at("Relations").at(key).get<int>() : 8;
                relations.push_back(
                    {other.at("Name"), std::to_string(state), std::to_string(other.at("Flag").get<int>())});
            }
        if (self.at("Duty").get<int>() >= 3) {
            auto old = before ? guild_named(*before, guild.at("Name")) : nullptr;
            for (auto &request : guild.at("DepartmentRequests")) {
                bool existed = old && std::find(old->at("DepartmentRequests").begin(),
                                                old->at("DepartmentRequests").end(),
                                                request) != old->at("DepartmentRequests").end();
                if (!existed)
                    append(result,
                           protocol::guild::show_department(request.at("Applicant"), request.at("Name"),
                                                            request.at("Explanation")));
            }
        }
    }
    rows(result, protocol::guild::Members, members);
    append(result, protocol::guild::clear(protocol::guild::Applicants));
    append(result, protocol::guild::applicants(names));
    for (auto &packet : protocol::guild::rows(protocol::guild::Applicants, applicants))
        append(result, std::move(packet));
    rows(result, protocol::guild::Relations, relations);
    return result;
}
std::vector<Bytes> guild_list(const Json &document) {
    auto packets = std::vector<Bytes>{protocol::guild::show_all()};
    Json values = Json::array();
    for (auto &guild : document.at("Guilds"))
        values.push_back({guild.at("Name"), std::to_string(guild.at("Flag").get<int>()),
                          std::to_string(guild.at("Commerce").get<int>()),
                          std::to_string(guild.at("Industry").get<int>()), guild.at("Tenet")});
    for (auto &packet : protocol::guild::rows(protocol::guild::Guilds, values))
        packets.push_back(std::move(packet));
    if (values.empty())
        packets.push_back(protocol::system_message("No guild has been founded yet."));
    return packets;
}
bool refresh_guild_profiles(Json &document, const Json &profiles) {
    bool changed = false;
    for (auto &guild : document.at("Guilds"))
        for (auto &member : guild.at("Members")) {
            auto profile = online(profiles, member.at("Name"));
            if (!profile)
                continue;
            for (auto [target, source] : {std::pair{"Name", "Name"},
                                          {"Photo", "Photo"},
                                          {"Nationality", "Country"},
                                          {"Title", "Title"},
                                          {"SkillLevel", "Skills"}})
                if (member.at(target) != profile->at(source)) {
                    member.at(target) = profile->at(source);
                    changed = true;
                }
        }
    return changed;
}
} // namespace vco::social
