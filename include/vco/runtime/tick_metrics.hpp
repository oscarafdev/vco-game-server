#pragma once
#include "vco/common.hpp"
#include <algorithm>
#include <array>
#include <cmath>
namespace vco::runtime {
// Bounded in-memory observations. Inspection never changes simulation or durable game state.
class TickMetrics {
    struct Sample {
        double work, lag;
    };
    std::array<Sample, 2048> samples_{};
    std::uint64_t count_ = 0, overruns_ = 0;
    double maximum_work_ = 0, maximum_lag_ = 0;
    static Json statistics(std::vector<double> values) {
        if (values.empty())
            return {{"Mean", 0}, {"P50", 0}, {"P95", 0}, {"P99", 0}};
        std::sort(values.begin(), values.end());
        double sum = 0;
        for (auto value : values)
            sum += value;
        auto percentile = [&](double p) { return values.at(std::size_t(std::ceil(values.size() * p)) - 1); };
        return {{"Mean", sum / values.size()},
                {"P50", percentile(.50)},
                {"P95", percentile(.95)},
                {"P99", percentile(.99)}};
    }

  public:
    void record(double work_ms, double lag_ms, double interval_ms) {
        samples_[count_ % samples_.size()] = {work_ms, lag_ms};
        ++count_;
        maximum_work_ = std::max(maximum_work_, work_ms);
        maximum_lag_ = std::max(maximum_lag_, lag_ms);
        if (lag_ms > interval_ms || work_ms > interval_ms)
            ++overruns_;
    }
    Json snapshot() const {
        auto size = std::min<std::uint64_t>(count_, samples_.size());
        std::vector<double> work, lag;
        work.reserve(size);
        lag.reserve(size);
        for (std::size_t i = 0; i < size; ++i) {
            work.push_back(samples_[i].work);
            lag.push_back(samples_[i].lag);
        }
        return {{"Ticks", count_},
                {"WindowTicks", size},
                {"OverIntervalTicks", overruns_},
                {"WorkMilliseconds", statistics(std::move(work))},
                {"LagMilliseconds", statistics(std::move(lag))},
                {"MaximumWorkMilliseconds", maximum_work_},
                {"MaximumLagMilliseconds", maximum_lag_}};
    }
};
} // namespace vco::runtime
