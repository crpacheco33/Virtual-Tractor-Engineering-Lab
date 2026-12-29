#include "vtel/isobus.hpp"

#include <algorithm>
#include <cmath>

namespace vtel {
namespace {

void write_u16_le(std::array<std::uint8_t, 8>& data, std::size_t offset, std::uint16_t value) {
    data[offset] = static_cast<std::uint8_t>(value & 0xFFu);
    data[offset + 1] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
}

std::uint16_t read_u16_le(const std::array<std::uint8_t, 8>& data, std::size_t offset) {
    return static_cast<std::uint16_t>(data[offset] | (static_cast<std::uint16_t>(data[offset + 1]) << 8u));
}

}  // namespace

IsobusName educational_engine_name() {
    IsobusName name;
    name.identity_number = 0x1001;
    name.function = 0;
    name.vehicle_system = 1;
    return name;
}

IsobusName educational_implement_name() {
    IsobusName name;
    name.identity_number = 0x2002;
    name.function = 25;
    name.vehicle_system = 2;
    return name;
}

CanFrame encode_address_claim(std::uint8_t source_address, const IsobusName& name) {
    CanFrame frame;
    frame.id = encode_j1939_id(kJ1939PriorityInformational, kJ1939PgnAddressClaim, source_address, kJ1939GlobalAddress);
    frame.format = FrameFormat::Extended;
    frame.dlc = 8;
    const std::uint64_t packed =
        (static_cast<std::uint64_t>(name.identity_number) & 0x1FFFFFu) |
        ((static_cast<std::uint64_t>(name.manufacturer_code) & 0x7FFu) << 21u) |
        (static_cast<std::uint64_t>(name.ecu_instance) & 0x07u) << 32u |
        (static_cast<std::uint64_t>(name.function_instance) & 0x1Fu) << 35u |
        (static_cast<std::uint64_t>(name.function) << 40u) |
        (static_cast<std::uint64_t>(name.vehicle_system) & 0x7Fu) << 49u |
        (static_cast<std::uint64_t>(name.industry_group) & 0x07u) << 60u |
        (name.arbitrary_address_capable ? (1ull << 63u) : 0ull);
    for (std::size_t i = 0; i < 8; ++i) {
        frame.data[i] = static_cast<std::uint8_t>((packed >> (8u * i)) & 0xFFu);
    }
    return frame;
}

CanFrame encode_implement_status(const ImplementStatusSignals& signals) {
    CanFrame frame;
    frame.id = encode_j1939_id(kJ1939PriorityInformational, kJ1939PgnImplementStatus, kJ1939ImplementAddress);
    frame.format = FrameFormat::Extended;
    frame.dlc = 8;
    frame.data[0] = signals.implement_state;
    frame.data[1] = signals.flags;
    write_u16_le(frame.data, 2, signals.pressure_centi_bar);
    write_u16_le(frame.data, 4, signals.speed_centi_kph);
    write_u16_le(frame.data, 6, signals.sequence);
    return frame;
}

IsobusDecodeResult decode_isobus_frame(const CanFrame& frame) {
    IsobusDecodeResult result;
    if (frame.format != FrameFormat::Extended || !j1939_id_is_well_formed(frame.id) || frame.dlc != 8) {
        result.reason = "ISOBUS learning frames must be well-formed extended DLC 8 frames";
        return result;
    }
    result.id = decode_j1939_id(frame.id);
    if (result.id.pgn == kJ1939PgnAddressClaim) {
        if (result.id.pdu_specific != kJ1939GlobalAddress) {
            result.reason = "address claim must use the global destination";
            return result;
        }
        std::uint64_t packed = 0;
        for (std::size_t i = 0; i < 8; ++i) {
            packed |= static_cast<std::uint64_t>(frame.data[i]) << (8u * i);
        }
        result.name.identity_number = static_cast<std::uint32_t>(packed & 0x1FFFFFu);
        result.name.manufacturer_code = static_cast<std::uint16_t>((packed >> 21u) & 0x7FFu);
        result.name.ecu_instance = static_cast<std::uint8_t>((packed >> 32u) & 0x07u);
        result.name.function_instance = static_cast<std::uint8_t>((packed >> 35u) & 0x1Fu);
        result.name.function = static_cast<std::uint8_t>((packed >> 40u) & 0xFFu);
        result.name.vehicle_system = static_cast<std::uint8_t>((packed >> 49u) & 0x7Fu);
        result.name.industry_group = static_cast<std::uint8_t>((packed >> 60u) & 0x07u);
        result.name.arbitrary_address_capable = ((packed >> 63u) & 0x01u) != 0;
        if (result.name.manufacturer_code != 0x7FE) {
            result.reason = "educational NAME manufacturer code must be 0x7FE";
            return result;
        }
        result.quality = DecodeQuality::Good;
        return result;
    }
    if (result.id.pgn == kJ1939PgnImplementStatus) {
        if (result.id.source_address != kJ1939ImplementAddress) {
            result.reason = "implement status source address must be 0x84";
            return result;
        }
        result.implement.implement_state = frame.data[0];
        result.implement.flags = frame.data[1];
        result.implement.pressure_centi_bar = read_u16_le(frame.data, 2);
        result.implement.speed_centi_kph = read_u16_le(frame.data, 4);
        result.implement.sequence = read_u16_le(frame.data, 6);
        if (result.implement.implement_state > 1 || result.implement.pressure_centi_bar > 25000 ||
            result.implement.speed_centi_kph > 8000) {
            result.reason = "implement status payload is outside the documented range";
            return result;
        }
        result.quality = DecodeQuality::Good;
        return result;
    }
    result.reason = "PGN is outside the educational ISOBUS learning subset";
    return result;
}

bool isobus_frame_is_valid(const CanFrame& frame) {
    return decode_isobus_frame(frame).quality == DecodeQuality::Good;
}

void IsobusLearningNode::reset() {
    sequence_ = 0;
    claimed_ = false;
}

CanFrame IsobusLearningNode::claim_frame() const {
    return encode_address_claim(kJ1939ImplementAddress, educational_implement_name());
}

CanFrame IsobusLearningNode::publish_status(bool engine_running, double pressure_bar, double speed_kph) {
    ImplementStatusSignals signals;
    signals.implement_state = engine_running ? 1 : 0;
    signals.flags = engine_running ? 1 : 0;
    const double pressure = std::min(250.0, std::max(0.0, pressure_bar));
    const double speed = std::min(80.0, std::max(0.0, speed_kph));
    signals.pressure_centi_bar = static_cast<std::uint16_t>(std::lround(pressure * 100.0));
    signals.speed_centi_kph = static_cast<std::uint16_t>(std::lround(speed * 100.0));
    signals.sequence = sequence_;
    sequence_ = next_sequence(sequence_);
    return encode_implement_status(signals);
}

}  // namespace vtel
