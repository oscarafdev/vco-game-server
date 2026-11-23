#include "login_fixture.hpp"
#include "vco/protocol/password.hpp"
#include "vco/security/password_verifier.hpp"
void password_tests() {
    using namespace login_fixture;
    using namespace vco::protocol;
    const auto digest = password_digest("123456");
    check(hex(Bytes(digest.begin(), digest.end())) == "e10adc3949ba59abbe56e057f20f883e",
          "Beta MD5 agrees with an independent published test vector");
    auto packet = Writer(0).raw(encode_identity("passwordqa")).raw(encode_password(digest)).zeros(20).data;
    check(packet.size() == 86 && decode_password(packet) == digest,
          "Beta password uses distinct DES/XOR first half and original hexadecimal second half");
    check(decode_identity(packet) == "passwordqa", "Password encoding does not alter account identity");
    packet[50] = 'z';
    check(!decode_password(packet), "Malformed plaintext digest tail fails closed");
    check(!decode_password(Bytes(85)) && !decode_password(Bytes(87)),
          "Only complete original login layout accepted");
    const auto good = password_digest("Correct-111"), wrong = password_digest("correct-111");
    const auto record = security::make_password_verifier(good);
    const auto other = security::make_password_verifier(good);
    check(record["Salt"] != other["Salt"] && record["Verifier"] != other["Verifier"],
          "Identical passwords have independent random salts and stored verifiers");
    check(security::verify_password(good, record) && !security::verify_password(wrong, record),
          "Slow verifier accepts correct case-sensitive credentials only");
    auto malformed = record;
    malformed["Salt"][0] = 256;
    check(!security::valid_password_verifier(malformed) && !security::verify_password(good, Json::object()),
          "Malformed verifier cannot enable access");
    TemporaryDatabase fixture;
    {
        storage::Repository repository(fixture.path);
        seed(fixture.path, "login:passwordqa", document(Json::array({character("Retained", 654)})));
        const auto before = repository.apply({{"op", "load"}, {"account", "login:passwordqa"}});
        repository.register_credential("login:passwordqa", record);
        bool duplicate = false;
        try {
            repository.register_credential("login:passwordqa", other);
        } catch (const std::exception &) {
            duplicate = true;
        }
        check(duplicate, "Registration cannot silently overwrite an existing password");
        repository.register_credential("login:passwordqa", other, true);
        auto denied = repository.apply_batch({{{"op", "claimLogin"},
                                               {"account", "login:passwordqa"},
                                               {"owner", "old-password"},
                                               {"credentialRevision", 1}}});
        check(!denied[0]["ok"].get<bool>() && denied[0]["reauthenticate"],
              "Reset fences a password verification already in flight before it can claim an account");
        auto accepted = repository.apply_batch({{{"op", "claimLogin"},
                                                 {"account", "login:passwordqa"},
                                                 {"owner", "new-password"},
                                                 {"credentialRevision", 2}}});
        check(accepted[0]["ok"], "Current credential revision can acquire the canonical account");
        check(repository.apply({{"op", "load"}, {"account", "login:passwordqa"}}) == before,
              "Registration and password reset preserve exact account document and revision");
    }
    storage::Repository reopened(fixture.path);
    auto stored = reopened.apply({{"op", "credential"}, {"account", "login:passwordqa"}});
    check(stored["revision"] == 2 && security::verify_password(good, stored["verifier"]),
          "Credential salt, verifier and reset revision survive SQLite restart");
    check(!reopened.apply({{"op", "export"}})["accounts"]["login:passwordqa"].contains("verifier"),
          "Credential verifiers are outside character documents and game exports");
    std::cout << "PASS beta password layout, case sensitivity, independent salted KDF, local enrollment, "
                 "password reset fencing and exact progress retention across restart\n";
}
