#pragma once

#include "vtel/telemetry.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace vtel {

struct StorageHealth {
    bool available = false;
    std::string backend;
    std::string detail;
    std::uint64_t queued = 0;
    std::uint64_t dropped = 0;
};

class StorageEngine {
public:
    virtual ~StorageEngine() = default;
    virtual bool append_batch(const std::vector<TelemetryRecord>& records) = 0;
    virtual std::vector<TelemetryRecord> query_range(const std::string& run_id,
                                                     const std::string& start_time_ns,
                                                     const std::string& end_time_ns,
                                                     std::size_t limit = 0) = 0;
    virtual bool flush() = 0;
    virtual StorageHealth health() const = 0;
};

}  // namespace vtel
