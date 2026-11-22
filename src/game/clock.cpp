#include "vco/game/data.hpp"
#include <chrono>
namespace vco::game {
Json Data::time_state(int scene_id) const {
    auto clock = rules["Clock"];
    std::string epoch = clock.value("Epoch", std::string("2026-01-01"));
    std::chrono::year_month_day date{std::chrono::year(std::stoi(epoch.substr(0, 4))),
                                     std::chrono::month(std::stoi(epoch.substr(5, 2))),
                                     std::chrono::day(std::stoi(epoch.substr(8, 2)))};
    if (!date.ok())
        date = std::chrono::year(2026) / 1 / 1;
    auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now() -
                                                                    std::chrono::sys_days(date))
                       .count();
    auto hours = std::max<std::int64_t>(0, seconds / std::max(1, clock.value("HourSeconds", 60))),
         days = hours / 24, months = days / 30;
    Json state = {{"Hour", hours % 24},       {"WeatherType", config["World"]["Weather"]},
                  {"WindLevel", 1.f},         {"WindOrient", 0.f},
                  {"StreamOrient", 0.f},      {"Year", clock.value("StartYear", 1500) + months / 12},
                  {"Month", months % 12 + 1}, {"Day", days % 30 + 1}};
    auto city = rules["CityNames"].value(std::to_string(scene_id), std::string{});
    if (!city.empty() && packets.has("CityName"))
        state["CityName"] = city;
    return state;
}
} // namespace vco::game
