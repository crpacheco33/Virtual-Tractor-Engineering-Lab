#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vtel {

struct TelemetryRecord {
    int schema_version = 1;
    std::string run_id;
    std::string source_id;
    std::string sequence;
    std::string simulation_time_ns;
    std::string signal;
    double value = 0.0;
    std::string unit;
    std::string quality;
    std::string provenance;
};

struct DiagnosticEvent {
    std::string run_id;
    std::string source_id;
    std::string simulation_time_ns;
    std::string event_type;
    std::string detail;
};

inline std::string decimal_u64(std::uint64_t value) {
    return std::to_string(value);
}

}  // namespace vtel
