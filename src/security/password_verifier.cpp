#include "vco/security/password_verifier.hpp"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
namespace vco::security {
namespace {
constexpr int iterations = 600000;
constexpr std::size_t salt_size = 16, verifier_size = 32;
Bytes derive(const protocol::PasswordDigest &digest, const Bytes &salt) {
    Bytes result(verifier_size);
    if (PKCS5_PBKDF2_HMAC(reinterpret_cast<const char *>(digest.data()), static_cast<int>(digest.size()),
                          salt.data(), static_cast<int>(salt.size()), iterations, EVP_sha256(),
                          static_cast<int>(result.size()), result.data()) != 1)
        throw std::runtime_error("Password verifier unavailable");
    return result;
}
} // namespace
Json make_password_verifier(const protocol::PasswordDigest &digest) {
    Bytes salt(salt_size);
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1)
        throw std::runtime_error("Password salt unavailable");
    return {{"Format", "beta-pbkdf2-sha256-v1"},
            {"Iterations", iterations},
            {"Salt", salt},
            {"Verifier", derive(digest, salt)}};
}
bool valid_password_verifier(const Json &record) {
    if (!record.is_object() || !record.contains("Format") || !record.contains("Iterations") ||
        record["Format"] != "beta-pbkdf2-sha256-v1" || record["Iterations"] != iterations)
        return false;
    const auto bytes_valid = [&](const char *key, std::size_t size) {
        if (!record.contains(key) || !record[key].is_array() || record[key].size() != size)
            return false;
        for (const auto &byte : record[key])
            if (!byte.is_number_integer() || byte.get<std::int64_t>() < 0 || byte.get<std::int64_t>() > 255)
                return false;
        return true;
    };
    return bytes_valid("Salt", salt_size) && bytes_valid("Verifier", verifier_size);
}
bool verify_password(const protocol::PasswordDigest &digest, const Json &record) {
    if (!valid_password_verifier(record))
        return false;
    const auto salt = record.at("Salt").get<Bytes>(), expected = record.at("Verifier").get<Bytes>();
    if (salt.size() != salt_size || expected.size() != verifier_size)
        return false;
    auto actual = derive(digest, salt);
    const bool matched = CRYPTO_memcmp(actual.data(), expected.data(), actual.size()) == 0;
    OPENSSL_cleanse(actual.data(), actual.size());
    return matched;
}
} // namespace vco::security
