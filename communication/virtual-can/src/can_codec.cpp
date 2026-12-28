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

CanFrame encode_transmission_ecu_frame(const TransmissionEcuSignals& signals) {
    CanFrame frame;
    frame.id = kTransmissionEcuFrameId;
    frame.format = FrameFormat::Standard;
    frame.dlc = kEducationalFrameDlc;
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = signals.gear;
    write_u16_le(frame.data, 2, signals.rpm);
    write_u16_le(frame.data, 4, signals.speed_centi_kph);
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

TransmissionDecodeResult decode_transmission_ecu_frame(const CanFrame& frame) {
    TransmissionDecodeResult result;
    if (frame.format != FrameFormat::Standard) {
        result.reason = "frame format must be standard";
        return result;
    }
    if (frame.id != kTransmissionEcuFrameId) {
        result.reason = "frame id must be 0x200";
        return result;
    }
    if (frame.dlc != kEducationalFrameDlc) {
        result.reason = "DLC must be 8";
        return result;
    }
    result.signals.state = static_cast<EngineStateId>(frame.data[0]);
    result.signals.gear = frame.data[1];
    result.signals.rpm = read_u16_le(frame.data, 2);
    result.signals.speed_centi_kph = read_u16_le(frame.data, 4);
    result.signals.sequence = read_u16_le(frame.data, 6);
    if (static_cast<std::uint8_t>(result.signals.state) > 5) {
        result.reason = "state id is reserved or invalid";
        return result;
    }
    if (result.signals.gear > 4) {
        result.reason = "gear is outside the valid range";
        return result;
    }
    if (result.signals.rpm > 8000) {
        result.reason = "rpm is outside the valid range";
        return result;
    }
    if (result.signals.speed_centi_kph > 8000) {
        result.reason = "speed is outside the valid range";
        return result;
    }
    result.quality = DecodeQuality::Good;
    result.reason.clear();
    return result;
}

CanFrame encode_hydraulic_ecu_frame(const HydraulicEcuSignals& signals) {
    CanFrame frame;
    frame.id = kHydraulicEcuFrameId;
    frame.format = FrameFormat::Standard;
    frame.dlc = kEducationalFrameDlc;
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = static_cast<std::uint8_t>(signals.fault);
    write_u16_le(frame.data, 2, signals.pressure_centi_bar);
    write_u16_le(frame.data, 4, signals.valve_permille);
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

HydraulicDecodeResult decode_hydraulic_ecu_frame(const CanFrame& frame) {
    HydraulicDecodeResult result;
    if (frame.format != FrameFormat::Standard) {
        result.reason = "frame format must be standard";
        return result;
    }
    if (frame.id != kHydraulicEcuFrameId) {
        result.reason = "frame id must be 0x300";
        return result;
    }
    if (frame.dlc != kEducationalFrameDlc) {
        result.reason = "DLC must be 8";
        return result;
    }
    result.signals.state = static_cast<EngineStateId>(frame.data[0]);
    result.signals.fault = static_cast<EngineFaultCode>(frame.data[1]);
    result.signals.pressure_centi_bar = read_u16_le(frame.data, 2);
    result.signals.valve_permille = read_u16_le(frame.data, 4);
    result.signals.sequence = read_u16_le(frame.data, 6);
    if (static_cast<std::uint8_t>(result.signals.state) > 5) {
        result.reason = "state id is reserved or invalid";
        return result;
    }
    if (static_cast<std::uint8_t>(result.signals.fault) > 3) {
        result.reason = "fault code is reserved or invalid";
        return result;
    }
    if (result.signals.pressure_centi_bar > 25000) {
        result.reason = "pressure is outside the valid range";
        return result;
    }
    if (result.signals.valve_permille > 1000) {
        result.reason = "valve command is outside the valid range";
        return result;
    }
    result.quality = DecodeQuality::Good;
    result.reason.clear();
    return result;
}

CanFrame encode_vehicle_control_frame(const VehicleControlSignals& signals) {
    CanFrame frame;
    frame.id = kVehicleControlFrameId;
    frame.format = FrameFormat::Standard;
    frame.dlc = kEducationalFrameDlc;
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = static_cast<std::uint8_t>(signals.engine_state);
    frame.data[2] = signals.gear;
    frame.data[3] = signals.flags;
    write_u16_le(frame.data, 4, signals.speed_centi_kph);
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

VehicleControlDecodeResult decode_vehicle_control_frame(const CanFrame& frame) {
    VehicleControlDecodeResult result;
    if (frame.format != FrameFormat::Standard) {
        result.reason = "frame format must be standard";
        return result;
    }
    if (frame.id != kVehicleControlFrameId) {
        result.reason = "frame id must be 0x400";
        return result;
    }
    if (frame.dlc != kEducationalFrameDlc) {
        result.reason = "DLC must be 8";
        return result;
    }
    result.signals.state = static_cast<EngineStateId>(frame.data[0]);
    result.signals.engine_state = static_cast<EngineStateId>(frame.data[1]);
    result.signals.gear = frame.data[2];
    result.signals.flags = frame.data[3];
    result.signals.speed_centi_kph = read_u16_le(frame.data, 4);
    result.signals.sequence = read_u16_le(frame.data, 6);
    if (static_cast<std::uint8_t>(result.signals.state) > 5 ||
        static_cast<std::uint8_t>(result.signals.engine_state) > 5) {
        result.reason = "state id is reserved or invalid";
        return result;
    }
    if (result.signals.gear > 4) {
        result.reason = "gear is outside the valid range";
        return result;
    }
    if (result.signals.speed_centi_kph > 8000) {
        result.reason = "speed is outside the valid range";
        return result;
    }
    result.quality = DecodeQuality::Good;
    result.reason.clear();
    return result;
}

bool educational_frame_is_valid(const CanFrame& frame) {
    if (frame.id == kEngineEcuFrameId) {
        return engine_ecu_frame_is_valid(frame);
    }
    if (frame.id == kTransmissionEcuFrameId) {
        return decode_transmission_ecu_frame(frame).quality == DecodeQuality::Good;
    }
    if (frame.id == kHydraulicEcuFrameId) {
        return decode_hydraulic_ecu_frame(frame).quality == DecodeQuality::Good;
    }
    if (frame.id == kVehicleControlFrameId) {
        return decode_vehicle_control_frame(frame).quality == DecodeQuality::Good;
    }
    return false;
}

std::uint16_t next_sequence(std::uint16_t sequence) {
    return static_cast<std::uint16_t>(sequence + 1u);
}

}  // namespace vtel
