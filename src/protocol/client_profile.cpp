#include "vco/protocol/client_profile.hpp"
#include <stdexcept>

namespace vco::protocol {
ClientVariant client_variant(const Json &config) {
    const auto name = config.value("ClientProtocol", std::string("vco-beta"));
    if (name == "vco-beta")
        return ClientVariant::VcoBeta;
    if (name == "bbo")
        return ClientVariant::BountyBay;
    throw std::invalid_argument("Unsupported ClientProtocol: " + name);
}

Bytes canonical_auth_packet(std::span<const std::uint8_t> packet, ClientVariant variant) {
    if (variant == ClientVariant::BountyBay) {
        const auto id = Reader(packet).u16();
        if (id == 0x16) {
            // Original BBO password login: 32-byte identity and 32-byte digest,
            // followed by extended login metadata. Confirmed in the ENG client.
            if (packet.size() != 389)
                throw std::invalid_argument("Invalid BBO password login size");
            return Writer(0).raw(packet.subspan(2, 64)).zeros(20).data;
        }
        if (id == 0 || id == 0x15)
            throw std::invalid_argument("Unsupported BBO login method");
    }
    return Bytes(packet.begin(), packet.end());
}
} // namespace vco::protocol
