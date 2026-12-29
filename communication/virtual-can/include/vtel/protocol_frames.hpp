#pragma once

#include "vtel/can_frame.hpp"

#include <string>

namespace vtel {

bool laboratory_frame_is_accepted(const CanFrame& frame);
std::string laboratory_frame_source_id(const CanFrame& frame);
std::string describe_laboratory_frame(const CanFrame& frame);

}  // namespace vtel
