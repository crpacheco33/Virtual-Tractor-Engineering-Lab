#pragma once

#include "vtel/ingest_node.hpp"
#include "vtel/telemetry.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <unordered_map>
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
    void note_sequence(const RawFrameRecord& raw,
                       DecodeQuality quality,
                       std::uint16_t sequence,
                       const std::string& reason,
                       ProcessResult& result);

    bool live_connected_ = true;
    std::deque<TelemetryRecord> live_;
    std::uint64_t live_drops_ = 0;
    std::unordered_map<std::string, std::uint16_t> last_sequence_;
};

}  // namespace vtel
