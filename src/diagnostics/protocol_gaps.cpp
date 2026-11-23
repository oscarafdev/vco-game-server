#include "vco/diagnostics/protocol_gaps.hpp"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cctype>
#include <ctime>
#include <deque>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <thread>
namespace vco::diagnostics {
namespace {
std::string serialize(const Json &value, int indent = -1) {
    // A malformed/truncated text sample must never terminate the diagnostic worker.
    return value.dump(indent, ' ', false, Json::error_handler_t::replace);
}
std::string utc() {
    const auto now = std::chrono::system_clock::now();
    const auto time = std::chrono::system_clock::to_time_t(now);
    std::tm value{};
#ifdef _WIN32
    gmtime_s(&value, &time);
#else
    gmtime_r(&time, &value);
#endif
    std::ostringstream output;
    output << std::put_time(&value, "%Y-%m-%dT%H:%M:%SZ");
    return output.str();
}
std::string hex(std::span<const std::uint8_t> bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(bytes.size() * 2);
    for (auto byte : bytes) {
        result += digits[byte >> 4];
        result += digits[byte & 15];
    }
    return result;
}
void replace_file(const std::filesystem::path &path, const Json &value) {
    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        output.exceptions(std::ios::badbit | std::ios::failbit);
        output << serialize(value, 2) << '\n';
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) { // Windows does not replace an existing destination in rename().
        std::filesystem::remove(path);
        std::filesystem::rename(temporary, path);
    }
}
} // namespace
struct ProtocolGaps::State {
    bool enabled, closing = false, requested = false;
    std::size_t sample_bytes, queue_limit, issue_limit, log_bytes;
    std::string source;
    std::filesystem::path directory;
    mutable std::mutex mutex;
    std::condition_variable ready, drained;
    std::deque<Json> queue;
    std::thread worker;
    Json issues = Json::object(), published = Json::object();
    std::uint64_t accepted = 0, completed = 0, dropped = 0, overflow = 0, errors = 0;
    State(const Json &config, std::string name) : source(std::move(name)) {
        auto settings = config.value("ProtocolDiagnostics", Json::object());
        enabled = settings.value("Enabled", true);
        sample_bytes = std::clamp(settings.value("SampleBytes", 512), 0, 4096);
        queue_limit = std::clamp(settings.value("QueueLimit", 4096), 1, 65536);
        issue_limit = std::clamp(settings.value("MaxIssues", 4096), 1, 65536);
        log_bytes = std::clamp(settings.value("MaxLogBytes", 8 * 1024 * 1024), 1024, 64 * 1024 * 1024);
        directory = settings.value("Directory", std::string("logs/protocol"));
        if (auto override_path = std::getenv("VCO_PROTOCOL_DIAGNOSTICS_PATH"))
            directory = override_path;
        for (auto &character : source)
            if (!std::isalnum(static_cast<unsigned char>(character)) && character != '-' && character != '_')
                character = '_';
        if (source.empty())
            source = "service";
        if (!enabled)
            return;
        try {
            auto path = directory / (source + ".catalog.json");
            if (std::filesystem::exists(path)) {
                if (std::filesystem::file_size(path) > 64 * 1024 * 1024)
                    throw std::runtime_error("Protocol catalog exceeds the supported size");
                auto previous = read_json(path);
                if (previous.at("Schema") != 1 || previous.at("Source") != source ||
                    !previous.at("Issues").is_object())
                    throw std::runtime_error("Protocol catalog schema/source mismatch");
                dropped = previous.value("DroppedEvents", std::uint64_t{0});
                overflow = previous.value("UncataloguedEvents", std::uint64_t{0});
                errors += previous.value("WriteErrors", std::uint64_t{0});
                for (auto &[key, issue] : previous.at("Issues").items()) {
                    if (issues.size() >= issue_limit)
                        break;
                    if (!issue.is_object() || !issue.contains("Count") || !issue.at("Count").is_number_unsigned() ||
                        !issue.contains("Kind") || !issue.at("Kind").is_string() ||
                        !issue.contains("Code") || !issue.at("Code").is_string() ||
                        !issue.contains("Reason") || !issue.at("Reason").is_string() ||
                        !issue.contains("FirstUtc") || !issue.at("FirstUtc").is_string()) {
                        ++errors;
                        continue;
                    }
                    issues[key] = issue;
                }
            }
        } catch (const std::exception &) {
            ++errors;
        }
        worker = std::thread([this] { run(); });
    }
    Json catalog() {
        std::uint64_t lost, uncatalogued, failures;
        {
            std::lock_guard lock(mutex);
            lost = dropped;
            uncatalogued = overflow;
            failures = errors;
        }
        // Only this worker owns issues; copying a large catalog must not block producers.
        return {{"Schema", 1}, {"Source", source}, {"UpdatedUtc", utc()}, {"Issues", issues},
                {"DroppedEvents", lost}, {"UncataloguedEvents", uncatalogued}, {"WriteErrors", failures}};
    }
    void persist(const std::vector<Json> &events) {
        try {
            std::filesystem::create_directories(directory);
            auto path = directory / (source + ".events.jsonl");
            for (const auto &event : events) {
                auto line = serialize(event) + '\n';
                if (std::filesystem::exists(path) && std::filesystem::file_size(path) + line.size() > log_bytes) {
                    auto older = path;
                    older += ".1";
                    std::filesystem::remove(older);
                    std::filesystem::rename(path, older);
                }
                std::ofstream output(path, std::ios::app);
                output.exceptions(std::ios::badbit | std::ios::failbit);
                output << line;
            }
            replace_file(directory / (source + ".catalog.json"), catalog());
        } catch (const std::exception &) {
            std::lock_guard lock(mutex);
            if (errors++ == 0)
                log("diagnostics", "Could not persist protocol diagnostics for " + source);
        }
    }
    void run() {
        bool initial = true;
        for (;;) {
            std::deque<Json> batch;
            bool stop = false;
            {
                std::unique_lock lock(mutex);
                ready.wait_for(lock, std::chrono::seconds(2), [&] {
                    return closing || requested || queue.size() >= 64;
                });
                batch.swap(queue);
                stop = closing;
                requested = false;
            }
            std::vector<Json> events;
            for (auto &event : batch) {
                auto key = serialize(Json::array({event.at("Kind"), event.at("Code"), event.at("Reason")}));
                if (!issues.contains(key) && issues.size() >= issue_limit) {
                    std::lock_guard lock(mutex);
                    ++overflow;
                    continue;
                }
                auto &issue = issues[key];
                if (issue.is_null())
                    issue = {{"Kind", event.at("Kind")}, {"Code", event.at("Code")},
                             {"Reason", event.at("Reason")}, {"FirstUtc", event.at("Utc")},
                             {"Count", std::uint64_t{0}}, {"FirstSample", event}};
                const auto previous = issue.at("Count").get<std::uint64_t>();
                const auto count = previous == std::numeric_limits<std::uint64_t>::max() ? previous : previous + 1;
                issue["Count"] = count;
                issue["LastUtc"] = event.at("Utc");
                issue["LastSample"] = event;
                if ((count & (count - 1)) == 0) {
                    event["Count"] = count;
                    events.push_back(std::move(event));
                }
            }
            if (!batch.empty() || stop || initial)
                persist(events);
            initial = false;
            auto result = catalog();
            Json previous;
            {
                std::lock_guard lock(mutex);
                previous.swap(published);
                published = std::move(result);
                completed += batch.size();
            }
            drained.notify_all();
            if (stop)
                return;
        }
    }
};
ProtocolGaps::ProtocolGaps(const Json &config, std::string source)
    : state_(std::make_unique<State>(config, std::move(source))) {}
ProtocolGaps::~ProtocolGaps() {
    if (!state_->enabled)
        return;
    {
        std::lock_guard lock(state_->mutex);
        state_->closing = true;
    }
    state_->ready.notify_one();
    state_->worker.join();
}
void ProtocolGaps::record(std::string kind, std::string code, std::string reason, Json context,
                          std::span<const std::uint8_t> sample) noexcept {
    if (!state_->enabled)
        return;
    try {
        const auto context_text = serialize(context);
        if (context_text.size() > 8192)
            context = {{"Truncated", true}, {"Prefix", context_text.substr(0, 8192)}};
        const auto captured = sample.first(std::min(sample.size(), state_->sample_bytes));
        Json event = {{"Utc", utc()}, {"Source", state_->source}, {"Kind", kind.substr(0, 32)},
                      {"Code", code.substr(0, 96)}, {"Reason", reason.substr(0, 96)},
                      {"Context", std::move(context)}, {"Bytes", sample.size()},
                      {"SampleHex", hex(captured)}, {"Truncated", captured.size() < sample.size()}};
        if (sample.size() >= 2) {
            const auto opcode = std::uint16_t(sample[0] | (std::uint16_t(sample[1]) << 8));
            std::ostringstream formatted;
            formatted << "0x" << std::hex << std::setfill('0') << std::setw(4) << opcode;
            event["Opcode"] = opcode;
            event["OpcodeHex"] = formatted.str();
        }
        std::lock_guard lock(state_->mutex);
        if (state_->closing || state_->queue.size() >= state_->queue_limit) {
            ++state_->dropped;
            return;
        }
        state_->queue.push_back(std::move(event));
        ++state_->accepted;
        state_->ready.notify_one();
    } catch (...) {
        // Diagnostics must never reject a game input or change account progress.
        std::lock_guard lock(state_->mutex);
        ++state_->dropped;
    }
}
void ProtocolGaps::flush() {
    if (!state_->enabled)
        return;
    std::unique_lock lock(state_->mutex);
    const auto through = state_->accepted;
    state_->requested = true;
    state_->ready.notify_one();
    state_->drained.wait(lock, [&] { return state_->completed >= through; });
}
Json ProtocolGaps::snapshot() const {
    std::lock_guard lock(state_->mutex);
    auto result = state_->published;
    result["Enabled"] = state_->enabled;
    result["DroppedEvents"] = state_->dropped;
    return result;
}
} // namespace vco::diagnostics
