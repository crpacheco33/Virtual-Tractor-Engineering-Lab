#pragma once

#include "vtel/can_frame.hpp"

#include <cstdint>
#include <string>

namespace vtel {

inline constexpr std::uint8_t kJ1939PriorityInformational = 6;
inline constexpr std::uint8_t kJ1939EngineAddress = 0x80;
inline constexpr std::uint8_t kJ1939TransmissionAddress = 0x81;
inline constexpr std::uint8_t kJ1939HydraulicAddress = 0x82;
inline constexpr std::uint8_t kJ1939VehicleControlAddress = 0x83;
inline constexpr std::uint8_t kJ1939ImplementAddress = 0x84;
inline constexpr std::uint8_t kJ1939GlobalAddress = 0xFF;

inline constexpr std::uint32_t kJ1939PgnEngineStatus = 0xFF10;
inline constexpr std::uint32_t kJ1939PgnTransmissionStatus = 0xFF20;
inline constexpr std::uint32_t kJ1939PgnHydraulicStatus = 0xFF30;
inline constexpr std::uint32_t kJ1939PgnVehicleControlStatus = 0xFF40;
inline constexpr std::uint32_t kJ1939PgnImplementStatus = 0xFF50;
inline constexpr std::uint32_t kJ1939PgnAddressClaim = 0xEE00;

struct J1939IdFields {
    std::uint8_t priority = 0;
    std::uint8_t data_page = 0;
    std::uint8_t pdu_format = 0;
    std::uint8_t pdu_specific = 0;
    std::uint8_t source_address = 0;
    std::uint32_t pgn = 0;
    bool pdu1 = false;
};

struct J1939DecodeResult {
    DecodeQuality quality = DecodeQuality::Invalid;
    J1939IdFields id{};
    EngineEcuSignals engine{};
    TransmissionEcuSignals transmission{};
    HydraulicEcuSignals hydraulic{};
    VehicleControlSignals vehicle{};
    std::string reason;
};

std::uint32_t encode_j1939_id(std::uint8_t priority, std::uint32_t pgn, std::uint8_t source_address,
                              std::uint8_t destination_address = kJ1939GlobalAddress);
J1939IdFields decode_j1939_id(std::uint32_t can_id);
bool j1939_id_is_well_formed(std::uint32_t can_id);

CanFrame encode_j1939_engine_status(const EngineEcuSignals& signals);
CanFrame encode_j1939_transmission_status(const TransmissionEcuSignals& signals);
CanFrame encode_j1939_hydraulic_status(const HydraulicEcuSignals& signals);
CanFrame encode_j1939_vehicle_control_status(const VehicleControlSignals& signals);
J1939DecodeResult decode_j1939_frame(const CanFrame& frame);
bool j1939_frame_is_valid(const CanFrame& frame);

}  // namespace vtel
