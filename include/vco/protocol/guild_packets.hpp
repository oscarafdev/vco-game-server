#pragma once
#include "vco/protocol/packets.hpp"
namespace vco::protocol::guild {
inline constexpr int Guilds = 0, Members = 1, Applicants = 2, Relations = 4;
inline constexpr std::size_t RowsPerMessage = 8;
std::string cell(const std::string &text);
Bytes show_create();
Bytes show_all();
Bytes clear(int list);
Bytes remove(int list, const std::string &key);
std::vector<Bytes> rows(int list, const Json &values);
Bytes detail(const Json &guild, int member_limit);
Bytes applicants(const Json &names);
Bytes show_department(const std::string &applicant, const std::string &department,
                      const std::string &explanation);
} // namespace vco::protocol::guild
