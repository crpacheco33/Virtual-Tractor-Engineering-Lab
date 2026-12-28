#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace vtel {

inline constexpr std::uint32_t kEngineEcuFrameId = 0x100;
inline constexpr std::uint32_t kTransmissionEcuFrameId = 0x200;
inline constexpr std::uint32_t kHydraulicEcuFrameId = 0x300;
inline constexpr std::uint32_t kVehicleControlFrameId = 0x400;
inline constexpr std::uint8_t kEngineEcuFrameDlc = 8;
inline constexpr std::uint8_t kEducationalFrameDlc = 8;

enum class FrameFormat {
    Standard = 0,
    Extended = 1
};

struct CanFrame {
    std::uint32_t id = 0;
    FrameFormat format = FrameFormat::Standard;
    std::uint8_t dlc = 0;
    std::array<std::uint8_t, 8> data{};
};

enum class EngineStateId : std::uint8_t {
    Initializing = 0,
    Standby = 1,
    Running = 2,
    Warning = 3,
    Fault = 4,
    Shutdown = 5
};

enum class EngineFaultCode : std::uint8_t {
    None = 0,
    OvertempWarning = 1,
    OvertempCritical = 2,
    SensorInvalid = 3
};

struct EngineEcuSignals {
    EngineStateId state = EngineStateId::Initializing;
    EngineFaultCode fault = EngineFaultCode::None;
    std::uint16_t rpm = 0;
    std::int16_t temperature_centi_deg_c = 0;
    std::uint16_t sequence = 0;
};

enum class DecodeQuality {
    Good = 0,
    Invalid = 1
};

struct DecodeResult {
    DecodeQuality quality = DecodeQuality::Invalid;
    EngineEcuSignals signals{};
    std::string reason;
};

struct TransmissionEcuSignals {
    EngineStateId state = EngineStateId::Initializing;
    std::uint8_t gear = 0;
    std::uint16_t rpm = 0;
    std::uint16_t speed_centi_kph = 0;
    std::uint16_t sequence = 0;
};

struct HydraulicEcuSignals {
    EngineStateId state = EngineStateId::Initializing;
    EngineFaultCode fault = EngineFaultCode::None;
    std::uint16_t pressure_centi_bar = 0;
    std::uint16_t valve_permille = 0;
    std::uint16_t sequence = 0;
};

struct VehicleControlSignals {
    EngineStateId state = EngineStateId::Initializing;
    EngineStateId engine_state = EngineStateId::Initializing;
    std::uint8_t gear = 0;
    std::uint8_t flags = 0;
    std::uint16_t speed_centi_kph = 0;
    std::uint16_t sequence = 0;
};

struct TransmissionDecodeResult {
    DecodeQuality quality = DecodeQuality::Invalid;
    TransmissionEcuSignals signals{};
    std::string reason;
};

struct HydraulicDecodeResult {
    DecodeQuality quality = DecodeQuality::Invalid;
    HydraulicEcuSignals signals{};
    std::string reason;
};

struct VehicleControlDecodeResult {
    DecodeQuality quality = DecodeQuality::Invalid;
    VehicleControlSignals signals{};
    std::string reason;
};

CanFrame encode_engine_ecu_frame(const EngineEcuSignals& signals);
DecodeResult decode_engine_ecu_frame(const CanFrame& frame);
bool engine_ecu_frame_is_valid(const CanFrame& frame);
CanFrame encode_transmission_ecu_frame(const TransmissionEcuSignals& signals);
TransmissionDecodeResult decode_transmission_ecu_frame(const CanFrame& frame);
CanFrame encode_hydraulic_ecu_frame(const HydraulicEcuSignals& signals);
HydraulicDecodeResult decode_hydraulic_ecu_frame(const CanFrame& frame);
CanFrame encode_vehicle_control_frame(const VehicleControlSignals& signals);
VehicleControlDecodeResult decode_vehicle_control_frame(const CanFrame& frame);
bool educational_frame_is_valid(const CanFrame& frame);
std::uint16_t next_sequence(std::uint16_t sequence);

}  // namespace vtel
