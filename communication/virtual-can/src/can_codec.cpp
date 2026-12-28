#include "vtel/can_frame.hpp"

namespace vtel {
namespace {

void write_u16_le(std::array<std::uint8_t, 8>& data, std::size_t offset, std::uint16_t value) {
    data[offset] = static_cast<std::uint8_t>(value & 0xFFu);
    data[offset + 1] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
}

std::uint16_t read_u16_le(const std::array<std::uint8_t, 8>& data, std::size_t offset) {
    return static_cast<std::uint16_t>(data[offset] | (static_cast<std::uint16_t>(data[offset + 1]) << 8u));
}

std::int16_t read_i16_le(const std::array<std::uint8_t, 8>& data, std::size_t offset) {
    return static_cast<std::int16_t>(read_u16_le(data, offset));
}

}  // namespace

CanFrame encode_engine_ecu_frame(const EngineEcuSignals& signals) {
    CanFrame frame;
    frame.id = kEngineEcuFrameId;
    frame.format = FrameFormat::Standard;
    frame.dlc = kEngineEcuFrameDlc;
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = static_cast<std::uint8_t>(signals.fault);
    write_u16_le(frame.data, 2, signals.rpm);
    write_u16_le(frame.data, 4, static_cast<std::uint16_t>(signals.temperature_centi_deg_c));
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

DecodeResult decode_engine_ecu_frame(const CanFrame& frame) {
    DecodeResult result;
    if (frame.format != FrameFormat::Standard) {
        result.reason = "frame format must be standard";
        return result;
    }
    if (frame.id != kEngineEcuFrameId) {
        result.reason = "frame id must be 0x100";
        return result;
    }
    if (frame.dlc != kEngineEcuFrameDlc) {
        result.reason = "DLC must be 8";
        return result;
    }

    result.signals.state = static_cast<EngineStateId>(frame.data[0]);
    result.signals.fault = static_cast<EngineFaultCode>(frame.data[1]);
    result.signals.rpm = read_u16_le(frame.data, 2);
    result.signals.temperature_centi_deg_c = read_i16_le(frame.data, 4);
    result.signals.sequence = read_u16_le(frame.data, 6);

    const auto state_id = static_cast<std::uint8_t>(result.signals.state);
    const auto fault_code = static_cast<std::uint8_t>(result.signals.fault);
    if (state_id > 5) {
        result.reason = "state id is reserved or invalid";
        return result;
    }
    if (fault_code > 3) {
        result.reason = "fault code is reserved or invalid";
        return result;
    }
    if (result.signals.rpm > 8000) {
        result.reason = "rpm is outside the valid range";
        return result;
    }
    if (result.signals.temperature_centi_deg_c < -4000 || result.signals.temperature_centi_deg_c > 15000) {
        result.reason = "temperature is outside the valid range";
        return result;
    }

    result.quality = DecodeQuality::Good;
    result.reason.clear();
    return result;
}

bool engine_ecu_frame_is_valid(const CanFrame& frame) {
    return decode_engine_ecu_frame(frame).quality == DecodeQuality::Good;
}

std::uint16_t next_sequence(std::uint16_t sequence) {
    return static_cast<std::uint16_t>(sequence + 1u);
}

}  // namespace vtel
