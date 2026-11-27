#pragma once
#include "vco/protocol/codec.hpp"

namespace vco::protocol {
enum class ClientVariant { VcoBeta, BountyBay };

ClientVariant client_variant(const Json &config);
// BBO retained this practice battlefield under its original scene identifier.
// Keep logical zone/persistence IDs stable; resolve only client resources/wire IDs.
constexpr int client_scene_id(ClientVariant variant, int scene) {
    return variant == ClientVariant::BountyBay && scene == 1900007 ? 1900001 : scene;
}
constexpr std::size_t character_slots(ClientVariant variant) {
    return variant == ClientVariant::BountyBay ? 4 : 2;
}
// Canonical credentials retain the existing verifier, hashing and lease path.
// Web/third-party token logins are deliberately not interpreted as passwords.
Bytes canonical_auth_packet(std::span<const std::uint8_t> packet, ClientVariant variant);
} // namespace vco::protocol
