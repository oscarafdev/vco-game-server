#include "game_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/diagnostics/protocol_gaps.hpp"
#include <thread>
namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
struct Scratch {
    std::filesystem::path directory = std::filesystem::temp_directory_path() / ("vco-gaps-" + vco::game::uuid());
    ~Scratch() { std::error_code ignored; std::filesystem::remove_all(directory, ignored); }
};
const vco::Json *issue(const vco::Json &catalog, const char *kind, const char *code, const char *reason) {
    for (const auto &entry : catalog.at("Issues"))
        if (entry.at("Kind") == kind && entry.at("Code") == code && entry.at("Reason") == reason)
            return &entry;
    return nullptr;
}
} // namespace
void protocol_diagnostics_tests() {
    using namespace vco;
    Scratch scratch;
    auto config = game_fixture_settings();
    config["ProtocolDiagnostics"] = {{"Enabled", true}, {"Directory", scratch.directory.string()},
                                      {"SampleBytes", 8}, {"QueueLimit", 4096}, {"MaxIssues", 128},
                                      {"MaxLogBytes", 1024}};
    {
        diagnostics::ProtocolGaps recorder(config, "test");
        const Bytes raw(20, 0xab);
        for (int i = 0; i < 20; ++i)
            recorder.record("packet", "65000", "unhandled", {{"Session", "fixture"}}, raw);
        recorder.flush();
        auto catalog = recorder.snapshot();
        const auto found = issue(catalog, "packet", "65000", "unhandled");
        check(found && found->at("Count") == 20 && found->contains("FirstUtc") && found->contains("LastUtc"),
              "Repeated gaps aggregate complete counts and first/last timestamps");
        check(found->at("LastSample").at("SampleHex") == "abababababababab" &&
                  found->at("LastSample").at("Truncated") && found->at("LastSample").at("Bytes") == 20,
              "Binary sample is bounded and states its complete original length");
        for (int i = 0; i < 16; ++i)
            recorder.record("packet", "rotation-" + std::to_string(i), "unhandled", Json::object(), raw);
        recorder.flush();
        check(std::filesystem::exists(scratch.directory / "test.events.jsonl.1"),
              "Diagnostic event log rotates while cumulative catalog remains intact");
    }
    {
        diagnostics::ProtocolGaps reopened(config, "test");
        reopened.record("packet", "65000", "unhandled");
        reopened.flush();
        auto catalog = reopened.snapshot();
        check(issue(catalog, "packet", "65000", "unhandled")->at("Count") == 21,
              "Observed issue counts survive recorder restart");
    }
    {
        diagnostics::ProtocolGaps concurrent(config, "concurrent");
        std::vector<std::thread> producers;
        for (int i = 0; i < 4; ++i)
            producers.emplace_back([&] {
                for (int event = 0; event < 50; ++event)
                    concurrent.record("packet", "1", "unhandled");
            });
        for (auto &producer : producers)
            producer.join();
        concurrent.flush();
        auto catalog = concurrent.snapshot();
        check(issue(catalog, "packet", "1", "unhandled")->at("Count") == 200 &&
                  catalog.at("DroppedEvents") == 0,
              "Concurrent diagnostic producers preserve counts without writing on the caller threads");
    }
    {
        game::Data data(config);
        game::Player player(data, "diagnostic-player");
        auto character = data.character_defaults;
        character["Name"] = "DiagnosticFixture";
        character["Scene"] = 1024001;
        character["Position"] = {8, 23.16f, 16};
        player.document = {{"Characters", Json::array({character})}};
        player.begin();
        player.talk(100);
        player.checkpoint();
        auto before = player.character();
        player.handle(protocol::Writer(0x7777).u32(123).data);
        player.handle(protocol::Writer(0x10).zeros(28).cstring("FutureFeature 42").data);
        player.handle(protocol::Writer(9).u32(100).u32(0).u16(999).data);
        player.command({"PetSkill", "1"});
        player.command({"RebuildStatuary", "1"});
        player.handle(protocol::Writer(0x0b).cstring("hello fixture").data);
        player.handle(protocol::Writer(0x10).zeros(28).cstring("Stop").data);
        bool failed = false;
        try { player.handle(Bytes{1}); } catch (const std::exception &) { failed = true; }
        check(failed && !player.diagnostic_input && player.character() == before,
              "Diagnostics preserve handling/errors/account state and restore borrowed input lifetime");
        data.diagnostics.flush();
        auto catalog = data.diagnostics.snapshot();
        check(issue(catalog, "packet", "30583", "unhandled") &&
                  issue(catalog, "command", "FutureFeature", "unhandled") &&
                  issue(catalog, "npc_option", "999", "unhandled") &&
                  issue(catalog, "command", "PetSkill", "unimplemented") &&
                  issue(catalog, "command", "RebuildStatuary", "unimplemented") &&
                  issue(catalog, "text", "hello", "routed_as_chat") &&
                  issue(catalog, "packet", "short", "processing_error") &&
                  !issue(catalog, "command", "Stop", "unhandled"),
              "Real dispatch records unknown packets/commands/options, explicit stubs and errors, not valid stops");
        const auto command = issue(catalog, "command", "FutureFeature", "unhandled");
        check(command->at("LastSample").at("Context").at("Opcode") == 0x10 &&
                  command->at("LastSample").at("Context").at("Arguments")[1] == "42",
              "Directed command diagnostics retain opcode, arguments and player context");
    }
    {
        auto blocked = scratch.directory / "not-a-directory";
        std::ofstream(blocked) << "fixture";
        config["ProtocolDiagnostics"]["Directory"] = blocked.string();
        diagnostics::ProtocolGaps recorder(config, "failure");
        recorder.record("rpc", "packet", "timeout");
        recorder.flush();
        check(recorder.snapshot().at("WriteErrors") > 0, "File failures are visible and do not reject gameplay");
    }
    {
        auto limited = config;
        limited["ProtocolDiagnostics"]["Directory"] = scratch.directory.string();
        limited["ProtocolDiagnostics"]["MaxIssues"] = 1;
        diagnostics::ProtocolGaps recorder(limited, "limited");
        recorder.record("packet", "1", "unhandled");
        recorder.record("packet", "2", "unhandled");
        recorder.flush();
        auto catalog = recorder.snapshot();
        check(catalog.at("Issues").size() == 1 && catalog.at("UncataloguedEvents") == 1,
              "Bounded issue cardinality reports overflow instead of growing memory without limit");
    }
    {
        auto text_config = config;
        text_config["ProtocolDiagnostics"]["Directory"] = scratch.directory.string();
        diagnostics::ProtocolGaps recorder(text_config, "text");
        recorder.record("command", std::string(95, 'a') + "á", "unhandled",
                        {{"Text", std::string(8191, 'a') + "á"}});
        recorder.flush();
        auto catalog = read_json(scratch.directory / "text.catalog.json");
        check(catalog.at("Issues").size() == 1 && catalog.at("WriteErrors") == 0,
              "UTF8 truncated at sample boundaries still produces a valid durable diagnostic catalog");
    }
    {
        config["ProtocolDiagnostics"]["Enabled"] = false;
        diagnostics::ProtocolGaps disabled(config, "disabled");
        disabled.record("packet", "1", "unhandled");
        disabled.flush();
        check(!disabled.snapshot().at("Enabled"), "Recorder can be disabled without a worker or output files");
    }
    std::cout << "PASS asynchronous protocol diagnostics: dispatch, samples, aggregation, rotation, restart, errors and no account mutations\n";
}
