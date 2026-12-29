#include "vtel/realtime_lab.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vtel {
namespace {

std::uint64_t nearest_rank(const std::vector<std::uint64_t>& sorted, double percentile) {
    if (sorted.empty()) {
        return 0;
    }
    const double rank = std::ceil((percentile / 100.0) * static_cast<double>(sorted.size()));
    std::size_t index = rank < 1.0 ? 0 : static_cast<std::size_t>(rank) - 1;
    if (index >= sorted.size()) {
        index = sorted.size() - 1;
    }
    return sorted[index];
}

}  // namespace

void finalize_native_metrics(NativeExperimentReport& report, std::uint64_t wall_ns) {
    report.wcet_claimed = false;
    if (report.samples.empty()) {
        report.min_latency_ns = 0;
        return;
    }

    std::vector<std::uint64_t> latencies;
    latencies.reserve(report.samples.size());
    std::uint64_t latency_sum = 0;
    std::uint64_t execution_sum = 0;
    report.min_latency_ns = report.samples.front().latency_ns;
    report.max_latency_ns = report.samples.front().latency_ns;
    report.max_execution_ns = 0;
    report.deadline_misses = 0;
    for (const auto& sample : report.samples) {
        latencies.push_back(sample.latency_ns);
        latency_sum += sample.latency_ns;
        execution_sum += sample.execution_ns;
        report.min_latency_ns = std::min(report.min_latency_ns, sample.latency_ns);
        report.max_latency_ns = std::max(report.max_latency_ns, sample.latency_ns);
        report.max_execution_ns = std::max(report.max_execution_ns, sample.execution_ns);
        if (sample.deadline_miss) {
            ++report.deadline_misses;
        }
    }

    report.avg_latency_ns = latency_sum / report.samples.size();
    std::sort(latencies.begin(), latencies.end());
    const std::size_t mid = latencies.size() / 2;
    if (latencies.size() % 2 == 0) {
        report.median_latency_ns = (latencies[mid - 1] + latencies[mid]) / 2;
    } else {
        report.median_latency_ns = latencies[mid];
    }
    report.p95_latency_ns = nearest_rank(latencies, 95.0);
    report.p99_latency_ns = nearest_rank(latencies, 99.0);
    report.p999_latency_ns = nearest_rank(latencies, 99.9);
    report.jitter_range_ns = report.max_latency_ns - report.min_latency_ns;

    if (report.samples.size() > 1) {
        double variance = 0.0;
        for (const auto latency : latencies) {
            const double delta = static_cast<double>(latency) - static_cast<double>(report.avg_latency_ns);
            variance += delta * delta;
        }
        variance /= static_cast<double>(report.samples.size() - 1);
        report.jitter_ns = static_cast<std::uint64_t>(std::sqrt(variance));
    } else {
        report.jitter_ns = 0;
    }

    report.cpu_utilization = wall_ns == 0 ? 0.0 : static_cast<double>(execution_sum) / static_cast<double>(wall_ns);

    report.latency_histogram.clear();
    const std::uint64_t span = std::max<std::uint64_t>(1, report.max_latency_ns - report.min_latency_ns);
    constexpr std::uint32_t kBins = 8;
    const std::uint64_t width = std::max<std::uint64_t>(1, (span + kBins - 1) / kBins);
    for (std::uint32_t i = 0; i < kBins; ++i) {
        HistogramBin bin;
        bin.lower_ns = report.min_latency_ns + static_cast<std::uint64_t>(i) * width;
        bin.upper_ns = bin.lower_ns + width;
        report.latency_histogram.push_back(bin);
    }
    for (const auto latency : latencies) {
        std::uint64_t offset = latency - report.min_latency_ns;
        std::size_t index = static_cast<std::size_t>(offset / width);
        if (index >= report.latency_histogram.size()) {
            index = report.latency_histogram.size() - 1;
        }
        ++report.latency_histogram[index].count;
    }
}

}  // namespace vtel
