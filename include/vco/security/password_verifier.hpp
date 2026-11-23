#pragma once
#include "vco/protocol/password.hpp"
namespace vco::security {
// Stores a slow salted verifier of the beta credential, never plaintext or the reusable wire digest.
Json make_password_verifier(const protocol::PasswordDigest &digest);
bool valid_password_verifier(const Json &record);
bool verify_password(const protocol::PasswordDigest &digest, const Json &record);
} // namespace vco::security
