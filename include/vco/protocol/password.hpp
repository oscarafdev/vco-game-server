#pragma once
#include "vco/common.hpp"
#include <array>
#include <optional>
#include <span>
#include <string_view>
namespace vco::protocol {
using PasswordDigest = std::array<std::uint8_t, 16>;
PasswordDigest password_digest(std::string_view password);
Bytes encode_password(const PasswordDigest &digest);
std::optional<PasswordDigest> decode_password(std::span<const std::uint8_t> login_packet);
} // namespace vco::protocol
