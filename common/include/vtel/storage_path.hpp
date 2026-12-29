#pragma once

#include <string>

namespace vtel {

bool storage_path_is_forbidden(const std::string& path);
std::string storage_path_reject_reason(const std::string& path);

}  // namespace vtel
