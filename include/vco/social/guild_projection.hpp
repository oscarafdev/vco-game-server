#pragma once
#include "vco/protocol/guild_packets.hpp"
namespace vco::social {
struct GuildMembership {
    const Json *guild = nullptr, *member = nullptr;
};
GuildMembership guild_membership(const Json &document, const std::string &name);
const Json *guild_named(const Json &document, const std::string &name);
int guild_member_limit(const Json &guild, const Json &contracts);
Json guild_projection(const Json &document, const Json &contracts, const Json &profiles,
                      const std::string &name, const Json *before = nullptr);
std::vector<Bytes> guild_list(const Json &document);
bool refresh_guild_profiles(Json &document, const Json &profiles);
} // namespace vco::social
