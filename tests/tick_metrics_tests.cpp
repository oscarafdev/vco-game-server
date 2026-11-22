#include "vco/runtime/tick_metrics.hpp"
void tick_metrics_tests() {
    vco::runtime::TickMetrics metrics;
    if (metrics.snapshot()["Ticks"] != 0)
        throw std::runtime_error("Empty metrics must be inspectable");
    for (int i = 1; i <= 4; ++i)
        metrics.record(i, (i - 1) * 10, 50);
    auto sample = metrics.snapshot();
    if (sample["WorkMilliseconds"]["Mean"] != 2.5 || sample["WorkMilliseconds"]["P50"] != 2 ||
        sample["WorkMilliseconds"]["P95"] != 4 || sample["OverIntervalTicks"] != 0 ||
        metrics.snapshot() != sample)
        throw std::runtime_error(
            "Tick timing inspection must report deterministic percentiles without resetting observations");
    for (int i = 0; i < 3000; ++i)
        metrics.record(60, 0, 50);
    sample = metrics.snapshot();
    if (sample["WindowTicks"] != 2048 || sample["Ticks"] != 3004 || sample["OverIntervalTicks"] != 3000 ||
        sample["WorkMilliseconds"]["P99"] != 60)
        throw std::runtime_error(
            "Timing history must stay bounded while lifetime counts and overrun totals are retained");
    std::cout << "PASS bounded read-only fixed-tick timing metrics, percentiles and interval overrun "
                 "observations\n";
}
