#pragma once

#include "vtel/can_frame.hpp"
#include "vtel/hal.h"
#include "vtel/hal_context.hpp"

namespace vtel {

inline void publish_hal_frame(HalContext& hal, const CanFrame& frame) {
    VtelCanFrameC c_frame{};
    c_frame.id = frame.id;
    c_frame.format = frame.format == FrameFormat::Extended ? 1 : 0;
    c_frame.dlc = frame.dlc;
    for (std::uint8_t i = 0; i < 8; ++i) {
        c_frame.data[i] = frame.data[i];
    }
    vtel_hal_can_send(as_c_context(&hal), &c_frame);
}

}  // namespace vtel
