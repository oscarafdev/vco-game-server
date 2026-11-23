#include "vco/protocol/password.hpp"
#include "vco/protocol/beta_cipher.hpp"
#include <algorithm>
#include <openssl/evp.h>
namespace vco::protocol {
namespace {
constexpr std::array<std::uint8_t, 16> keys{0x10, 0x6e, 0xba, 0x55, 0x77, 0x61, 0xc7, 0x7e,
                                            0x1e, 0xea, 0x0d, 0xeb, 0x67, 0x62, 0x93, 0xdc};
constexpr std::array<std::uint32_t, 4> mask{0xf24d83e5, 0xab2526d8, 0x32b93688, 0xaffdfe20};
void xor_mask(Bytes &field) {
    for (std::size_t i = 0; i < field.size(); ++i)
        field[i] ^= mask[i / 4] >> (8 * (i % 4));
}
int hex_digit(std::uint8_t value) {
    if (value >= '0' && value <= '9')
        return value - '0';
    if (value >= 'a' && value <= 'f')
        return value - 'a' + 10;
    if (value >= 'A' && value <= 'F')
        return value - 'A' + 10;
    return -1;
}
} // namespace
PasswordDigest password_digest(std::string_view password) {
    PasswordDigest digest{};
    unsigned int length = 0;
    // MD5 is dictated by the original client. Stored verifiers use a separate slow salted KDF.
    if (EVP_Digest(password.data(), password.size(), digest.data(), &length, EVP_md5(), nullptr) != 1 ||
        length != digest.size())
        throw std::runtime_error("Beta password digest unavailable");
    return digest;
}
Bytes encode_password(const PasswordDigest &digest) {
    constexpr char hex[] = "0123456789abcdef";
    Bytes field;
    for (const auto byte : digest) {
        field.push_back(hex[byte >> 4]);
        field.push_back(hex[byte & 15]);
    }
    Bytes encrypted(field.begin(), field.begin() + 16);
    xor_mask(encrypted);
    detail::beta_cipher(encrypted, keys, false);
    std::copy(encrypted.begin(), encrypted.end(), field.begin());
    return field;
}
std::optional<PasswordDigest> decode_password(std::span<const std::uint8_t> packet) {
    if (packet.size() != 86 || packet[0] || packet[1])
        return std::nullopt;
    Bytes field(packet.begin() + 34, packet.begin() + 66);
    Bytes encrypted(field.begin(), field.begin() + 16);
    detail::beta_cipher(encrypted, keys, true);
    xor_mask(encrypted);
    std::copy(encrypted.begin(), encrypted.end(), field.begin());
    PasswordDigest result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        const int high = hex_digit(field[2 * i]), low = hex_digit(field[2 * i + 1]);
        if (high < 0 || low < 0)
            return std::nullopt;
        result[i] = (high << 4) | low;
    }
    return result;
}
} // namespace vco::protocol
