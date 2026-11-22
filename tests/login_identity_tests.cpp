#include "login_fixture.hpp"
void login_identity_tests() {
    using namespace login_fixture;
    check(protocol::decode_identity(packet(first)) == "vcotest", "Captured original beta identity decodes");
    check(protocol::decode_identity(packet(second)) == "vcotest",
          "Account identity ignores variable encrypted padding");
    check(protocol::decode_identity(packet(control)).empty(),
          "Control prefix must not merge identities implicitly");
    check(protocol::decode_identity(Bytes(33)).empty(), "Truncated credentials fail closed");
    check(protocol::decode_legacy_identity(first.substr(0, 32)) == "vcotest" &&
              protocol::decode_legacy_identity(second.substr(0, 32)) == "vcotest",
          "Both captured legacy keys decode");
    check(protocol::decode_legacy_identity(control.substr(0, 32)).empty() &&
              protocol::decode_legacy_identity("_unclaimed").empty(),
          "Unknown legacy identifiers need an explicit alias");
    check(protocol::normalize_identity("VcoTest") == "vcotest" &&
              protocol::normalize_identity("A-b.c_9") == "a-b.c_9",
          "Original ASCII identity normalization");
    for (const std::string &invalid :
         std::vector<std::string>{"", "bad name", "niño", "a/b", std::string(32, 'a')})
        check(protocol::normalize_identity(invalid).empty(), "Invalid account identity remains invalid");
    auto full = protocol::encode_identity("sixteen_12345678");
    check(protocol::decode_legacy_identity(hex(full).substr(0, 32)).empty(),
          "Legacy block without NUL cannot infer a longer username");
    check(protocol::decode_legacy_identity(std::string(32, 'z')).empty(),
          "Legacy hex parser rejects invalid digits");
    std::cout << "PASS captured beta identities, variable padding, legacy blocks, ASCII normalization and "
                 "incomplete identity refusal\n";
}
