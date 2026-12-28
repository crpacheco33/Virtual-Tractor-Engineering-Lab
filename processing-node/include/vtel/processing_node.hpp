#pragma once

#include "vtel/ingest_node.hpp"
#include "vtel/telemetry.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace vtel {

inline constexpr std::size_t kLiveQueueCapacity = 64;

struct ProcessResult {
    std::vector<TelemetryRecord> records;
    std::vector<DiagnosticEvent> events;
};

class ProcessingNode {
public:
    ProcessResult process(const RawFrameRecord& raw);
    void publish_live(const TelemetryRecord& record);
    std::optional<TelemetryRecord> pop_live();
    void disconnect_live();
    void connect_live();
    bool live_connected() const { return live_connected_; }
    std::uint64_t live_drops() const { return live_drops_; }
    std::size_t live_depth() const { return live_.size(); }
    void reset();

private:
    bool live_connected_ = true;
    std::deque<TelemetryRecord> live_;
    std::uint64_t live_drops_ = 0;
    bool have_last_sequence_ = false;
    std::uint16_t last_sequence_ = 0;
};

}  // namespace vtel
