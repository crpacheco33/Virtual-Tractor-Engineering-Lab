#pragma once

#include "vtel/realtime_lab.hpp"

#include <cstdint>
#include <string>

namespace vtel {

void finalize_native_metrics(NativeExperimentReport& report, std::uint64_t wall_ns);
std::string find_helper_binary(const std::string& name);

}  // namespace vtel
