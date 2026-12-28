#pragma once

#include "vtel/telemetry.hpp"

#include <map>
#include <optional>
#include <string>

namespace vtel {

std::string json_escape(const std::string& value);
std::string telemetry_to_json(const TelemetryRecord& record);
std::optional<std::map<std::string, std::string>> parse_flat_json_object(const std::string& text);
std::optional<double> json_number_field(const std::map<std::string, std::string>& object, const std::string& key);
std::optional<std::string> json_string_field(const std::map<std::string, std::string>& object, const std::string& key);

}  // namespace vtel
