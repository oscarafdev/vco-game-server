#include "vco/protocol/beta_cipher.hpp"
#include "vco/protocol/packets.hpp"
#include <array>
#include <cctype>
#include <openssl/evp.h>
#include <openssl/provider.h>
namespace vco::protocol {
namespace {
constexpr std::array<std::uint8_t, 16> keys{0x66, 0xf9, 0x28, 0xe8, 0xa1, 0,    0x9b, 0x76,
                                            0x29, 0xa0, 0x1f, 0x8d, 0xef, 0x45, 0x89, 0x19};
constexpr std::array<std::uint32_t, 8> mask{0xf8ebd0a7, 0xc4badc9c, 0xa84fd0a2, 0x74cf24b7,
                                            0x26e24c92, 0x38efda09, 0xc3b2d047, 0x28efd49c};
void des(Bytes &input, const std::array<std::uint8_t, 16> &keys, int key, bool encrypt) {
    static auto default_provider = OSSL_PROVIDER_load(nullptr, "default");
    static auto provider = OSSL_PROVIDER_load(nullptr, "legacy");
    if (!provider || !default_provider)
        throw std::runtime_error("DES legacy provider unavailable");
    std::unique_ptr<EVP_CIPHER, decltype(&EVP_CIPHER_free)> cipher(
        EVP_CIPHER_fetch(nullptr, "DES-ECB", "provider=legacy"), EVP_CIPHER_free);
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> context(EVP_CIPHER_CTX_new(),
                                                                            EVP_CIPHER_CTX_free);
    if (!cipher || !context ||
        EVP_CipherInit_ex(context.get(), cipher.get(), nullptr, keys.data() + key, nullptr, encrypt) != 1 ||
        EVP_CIPHER_CTX_set_padding(context.get(), 0) != 1)
        throw std::runtime_error("DES init failed");
    Bytes output(input.size() + 8);
    int length = 0, last = 0;
    if (EVP_CipherUpdate(context.get(), output.data(), &length, input.data(), input.size()) != 1 ||
        EVP_CipherFinal_ex(context.get(), output.data() + length, &last) != 1)
        throw std::runtime_error("DES failed");
    output.resize(length + last);
    input = std::move(output);
}
void swap_middle(Bytes &input) {
    for (std::size_t block = 0; block < input.size(); block += 16)
        for (int i = 0; i < 4; ++i)
            std::swap(input[block + 4 + i], input[block + 8 + i]);
}
void xor_mask(Bytes &input) {
    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] ^= mask[i / 4] >> (8 * (i % 4));
}
bool valid(const std::string &name) {
    return !name.empty() && name.size() <= 31 && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
               c == '-' || c == '.';
    });
}
std::string decode_field(std::span<const std::uint8_t> field) {
    Bytes clear(field.begin(), field.end());
    detail::beta_cipher(clear, keys, true);
    xor_mask(clear);
    auto end = std::find(clear.begin(), clear.end(), 0);
    if (end == clear.end())
        return {};
    return normalize_identity(std::string(clear.begin(), end));
}
} // namespace
void detail::beta_cipher(Bytes &field, const std::array<std::uint8_t, 16> &field_keys, bool decrypt) {
    if (field.empty() || field.size() % 16 != 0)
        throw std::invalid_argument("Beta encrypted field must contain complete 16-byte blocks");
    des(field, field_keys, 0, !decrypt);
    swap_middle(field);
    des(field, field_keys, 8, decrypt);
    swap_middle(field);
    des(field, field_keys, 0, !decrypt);
}
std::string normalize_identity(const std::string &name) {
    if (!valid(name))
        return {};
    auto result = name;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; });
    return result;
}
std::string decode_legacy_identity(const std::string &key) {
    if (key.size() != 32)
        return {};
    auto digit = [](unsigned char c) -> int {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    };
    Bytes field;
    for (std::size_t i = 0; i < key.size(); i += 2) {
        int high = digit(key[i]), low = digit(key[i + 1]);
        if (high < 0 || low < 0)
            return {};
        field.push_back((high << 4) | low);
    }
    return decode_field(field);
}
std::string decode_identity(std::span<const std::uint8_t> packet) {
    if (packet.size() < 86 || packet[0] || packet[1])
        return {};
    return decode_field(packet.subspan(2, 32));
}
Bytes encode_identity(const std::string &name) {
    if (!valid(name))
        throw std::invalid_argument("Invalid account name");
    Bytes field(32, 0);
    std::copy(name.begin(), name.end(), field.begin());
    xor_mask(field);
    detail::beta_cipher(field, keys, false);
    return field;
}
} // namespace vco::protocol
