#pragma once

#include "vtel/can_frame.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace vtel {

inline constexpr std::size_t kIngestQueueCapacity = 1024;

struct RawFrameRecord {
    std::string run_id;
    std::string source_id;
    std::string bus_id;
    CanFrame frame;
    std::uint64_t simulation_time_ns = 0;
    std::uint64_t host_receive_monotonic_ns = 0;
    std::uint64_t ingest_sequence = 0;
};

class IngestNode {
public:
    bool ingest(const CanFrame& frame,
                const std::string& run_id,
                const std::string& source_id,
                std::uint64_t simulation_time_ns,
                std::uint64_t host_receive_monotonic_ns);
    std::optional<RawFrameRecord> pop();
    std::size_t queue_depth() const { return queue_.size(); }
    std::uint64_t accepted() const { return accepted_; }
    std::uint64_t rejected() const { return rejected_; }
    std::uint64_t dropped() const { return dropped_; }
    void reset_counters();

private:
    std::deque<RawFrameRecord> queue_;
    std::uint64_t next_ingest_sequence_ = 1;
    std::uint64_t accepted_ = 0;
    std::uint64_t rejected_ = 0;
    std::uint64_t dropped_ = 0;
};

}  // namespace vtel
