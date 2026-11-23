#pragma once
#include "vco/common.hpp"
#include <array>
namespace vco::protocol::detail {
// Legacy client compatibility only; this fixed-key cipher is not modern transport security.
void beta_cipher(Bytes &field, const std::array<std::uint8_t, 16> &keys, bool decrypt);
} // namespace vco::protocol::detail
