#include "vtel/j1939.hpp"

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

CanFrame make_extended(std::uint32_t id) {
    CanFrame frame;
    frame.id = id;
    frame.format = FrameFormat::Extended;
    frame.dlc = 8;
    return frame;
}

bool known_status_pgn(std::uint32_t pgn) {
    return pgn == kJ1939PgnEngineStatus || pgn == kJ1939PgnTransmissionStatus ||
           pgn == kJ1939PgnHydraulicStatus || pgn == kJ1939PgnVehicleControlStatus;
}

}  // namespace

std::uint32_t encode_j1939_id(std::uint8_t priority,
                              std::uint32_t pgn,
                              std::uint8_t source_address,
                              std::uint8_t destination_address) {
    const std::uint32_t data_page = (pgn >> 16u) & 0x01u;
    const std::uint32_t pdu_format = (pgn >> 8u) & 0xFFu;
    std::uint32_t pdu_specific = pgn & 0xFFu;
    if (pdu_format < 240u) {
        pdu_specific = destination_address;
    }
    return (static_cast<std::uint32_t>(priority) & 0x07u) << 26u | data_page << 24u | pdu_format << 16u |
           pdu_specific << 8u | source_address;
}

J1939IdFields decode_j1939_id(std::uint32_t can_id) {
    J1939IdFields fields;
    fields.priority = static_cast<std::uint8_t>((can_id >> 26u) & 0x07u);
    fields.data_page = static_cast<std::uint8_t>((can_id >> 24u) & 0x01u);
    fields.pdu_format = static_cast<std::uint8_t>((can_id >> 16u) & 0xFFu);
    fields.pdu_specific = static_cast<std::uint8_t>((can_id >> 8u) & 0xFFu);
    fields.source_address = static_cast<std::uint8_t>(can_id & 0xFFu);
    fields.pdu1 = fields.pdu_format < 240u;
    fields.pgn = (static_cast<std::uint32_t>(fields.data_page) << 16u) |
                 (static_cast<std::uint32_t>(fields.pdu_format) << 8u);
    if (!fields.pdu1) {
        fields.pgn |= fields.pdu_specific;
    }
    return fields;
}

bool j1939_id_is_well_formed(std::uint32_t can_id) {
    return can_id <= 0x1FFFFFFFu && ((can_id >> 25u) & 0x01u) == 0u;
}

CanFrame encode_j1939_engine_status(const EngineEcuSignals& signals) {
    CanFrame frame = make_extended(
        encode_j1939_id(kJ1939PriorityInformational, kJ1939PgnEngineStatus, kJ1939EngineAddress));
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = static_cast<std::uint8_t>(signals.fault);
    write_u16_le(frame.data, 2, signals.rpm);
    write_u16_le(frame.data, 4, static_cast<std::uint16_t>(signals.temperature_centi_deg_c));
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

CanFrame encode_j1939_transmission_status(const TransmissionEcuSignals& signals) {
    CanFrame frame = make_extended(
        encode_j1939_id(kJ1939PriorityInformational, kJ1939PgnTransmissionStatus, kJ1939TransmissionAddress));
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = signals.gear;
    write_u16_le(frame.data, 2, signals.rpm);
    write_u16_le(frame.data, 4, signals.speed_centi_kph);
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

CanFrame encode_j1939_hydraulic_status(const HydraulicEcuSignals& signals) {
    CanFrame frame = make_extended(
        encode_j1939_id(kJ1939PriorityInformational, kJ1939PgnHydraulicStatus, kJ1939HydraulicAddress));
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = static_cast<std::uint8_t>(signals.fault);
    write_u16_le(frame.data, 2, signals.pressure_centi_bar);
    write_u16_le(frame.data, 4, signals.valve_permille);
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

CanFrame encode_j1939_vehicle_control_status(const VehicleControlSignals& signals) {
    CanFrame frame = make_extended(encode_j1939_id(
        kJ1939PriorityInformational, kJ1939PgnVehicleControlStatus, kJ1939VehicleControlAddress));
    frame.data[0] = static_cast<std::uint8_t>(signals.state);
    frame.data[1] = static_cast<std::uint8_t>(signals.engine_state);
    frame.data[2] = signals.gear;
    frame.data[3] = signals.flags;
    write_u16_le(frame.data, 4, signals.speed_centi_kph);
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

J1939DecodeResult decode_j1939_frame(const CanFrame& frame) {
    J1939DecodeResult result;
    if (frame.format != FrameFormat::Extended) {
        result.reason = "J1939 subset frames must use the extended format";
        return result;
    }
    if (!j1939_id_is_well_formed(frame.id)) {
        result.reason = "extended identifier is outside the 29-bit educational J1939 layout";
        return result;
    }
    if (frame.dlc != 8) {
        result.reason = "DLC must be 8";
        return result;
    }

    result.id = decode_j1939_id(frame.id);
    if (!known_status_pgn(result.id.pgn)) {
        result.reason = "PGN is outside the educational J1939 status subset";
        return result;
    }

    if (result.id.pgn == kJ1939PgnEngineStatus) {
        if (result.id.source_address != kJ1939EngineAddress) {
            result.reason = "engine status source address must be 0x80";
            return result;
        }
        result.engine.state = static_cast<EngineStateId>(frame.data[0]);
        result.engine.fault = static_cast<EngineFaultCode>(frame.data[1]);
        result.engine.rpm = read_u16_le(frame.data, 2);
        result.engine.temperature_centi_deg_c = read_i16_le(frame.data, 4);
        result.engine.sequence = read_u16_le(frame.data, 6);
        if (static_cast<std::uint8_t>(result.engine.state) > 5 ||
            static_cast<std::uint8_t>(result.engine.fault) > 3 || result.engine.rpm > 8000 ||
            result.engine.temperature_centi_deg_c < -4000 || result.engine.temperature_centi_deg_c > 15000) {
            result.reason = "engine status payload is outside the documented range";
            return result;
        }
    } else if (result.id.pgn == kJ1939PgnTransmissionStatus) {
        if (result.id.source_address != kJ1939TransmissionAddress) {
            result.reason = "transmission status source address must be 0x81";
            return result;
        }
        result.transmission.state = static_cast<EngineStateId>(frame.data[0]);
        result.transmission.gear = frame.data[1];
        result.transmission.rpm = read_u16_le(frame.data, 2);
        result.transmission.speed_centi_kph = read_u16_le(frame.data, 4);
        result.transmission.sequence = read_u16_le(frame.data, 6);
        if (static_cast<std::uint8_t>(result.transmission.state) > 5 || result.transmission.gear > 4 ||
            result.transmission.rpm > 8000 || result.transmission.speed_centi_kph > 8000) {
            result.reason = "transmission status payload is outside the documented range";
            return result;
        }
    } else if (result.id.pgn == kJ1939PgnHydraulicStatus) {
        if (result.id.source_address != kJ1939HydraulicAddress) {
            result.reason = "hydraulic status source address must be 0x82";
            return result;
        }
        result.hydraulic.state = static_cast<EngineStateId>(frame.data[0]);
        result.hydraulic.fault = static_cast<EngineFaultCode>(frame.data[1]);
        result.hydraulic.pressure_centi_bar = read_u16_le(frame.data, 2);
        result.hydraulic.valve_permille = read_u16_le(frame.data, 4);
        result.hydraulic.sequence = read_u16_le(frame.data, 6);
        if (static_cast<std::uint8_t>(result.hydraulic.state) > 5 ||
            static_cast<std::uint8_t>(result.hydraulic.fault) > 3 || result.hydraulic.pressure_centi_bar > 25000 ||
            result.hydraulic.valve_permille > 1000) {
            result.reason = "hydraulic status payload is outside the documented range";
            return result;
        }
    } else {
        if (result.id.source_address != kJ1939VehicleControlAddress) {
            result.reason = "vehicle control source address must be 0x83";
            return result;
        }
        result.vehicle.state = static_cast<EngineStateId>(frame.data[0]);
        result.vehicle.engine_state = static_cast<EngineStateId>(frame.data[1]);
        result.vehicle.gear = frame.data[2];
        result.vehicle.flags = frame.data[3];
        result.vehicle.speed_centi_kph = read_u16_le(frame.data, 4);
        result.vehicle.sequence = read_u16_le(frame.data, 6);
        if (static_cast<std::uint8_t>(result.vehicle.state) > 5 ||
            static_cast<std::uint8_t>(result.vehicle.engine_state) > 5 || result.vehicle.gear > 4 ||
            result.vehicle.speed_centi_kph > 8000) {
            result.reason = "vehicle control payload is outside the documented range";
            return result;
        }
    }

    result.quality = DecodeQuality::Good;
    result.reason.clear();
    return result;
}

bool j1939_frame_is_valid(const CanFrame& frame) {
    return decode_j1939_frame(frame).quality == DecodeQuality::Good;
}

}  // namespace vtel
