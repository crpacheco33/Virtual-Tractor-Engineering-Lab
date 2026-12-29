#pragma once

#include "vtel/can_frame.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace vtel {

inline constexpr std::uint32_t kUdsEngineRequestId = 0x7E0;
inline constexpr std::uint32_t kUdsEngineResponseId = 0x7E8;

inline constexpr std::uint8_t kUdsSessionDefault = 0x01;
inline constexpr std::uint8_t kUdsSessionExtended = 0x03;
inline constexpr std::uint8_t kUdsSidSessionControl = 0x10;
inline constexpr std::uint8_t kUdsSidClearDiagnosticInformation = 0x14;
inline constexpr std::uint8_t kUdsSidReadDtcInformation = 0x19;
inline constexpr std::uint8_t kUdsSidReadDataByIdentifier = 0x22;
inline constexpr std::uint8_t kUdsNegativeResponse = 0x7F;
inline constexpr std::uint8_t kUdsNrcServiceNotSupported = 0x11;
inline constexpr std::uint8_t kUdsNrcIncorrectLength = 0x13;
inline constexpr std::uint8_t kUdsNrcConditionsNotCorrect = 0x22;
inline constexpr std::uint8_t kUdsNrcRequestOutOfRange = 0x31;
inline constexpr std::uint8_t kUdsNrcSubFunctionNotSupported = 0x12;

inline constexpr std::uint16_t kUdsDidEngineRpm = 0xF100;
inline constexpr std::uint16_t kUdsDidCoolantTemperature = 0xF101;
inline constexpr std::uint16_t kUdsDidEngineState = 0xF102;
inline constexpr std::uint16_t kUdsDidEngineFault = 0xF103;

inline constexpr std::uint32_t kUdsDtcOvertempWarning = 0x010101;
inline constexpr std::uint32_t kUdsDtcOvertempCritical = 0x010201;
inline constexpr std::uint32_t kUdsDtcSensorInvalid = 0x010301;

struct UdsEngineView {
    EngineStateId state = EngineStateId::Initializing;
    EngineFaultCode fault = EngineFaultCode::None;
    bool fault_latched = false;
    std::uint16_t rpm = 0;
    std::int16_t temperature_centi_deg_c = 0;
    double temperature_c = 20.0;
    bool sample_valid = false;
};

struct UdsSession {
    std::uint8_t session = kUdsSessionDefault;
};

struct UdsHandleResult {
    bool handled = false;
    bool clear_requested = false;
    std::optional<CanFrame> response;
    std::string summary;
};

CanFrame encode_uds_single_frame(std::uint32_t can_id, const std::uint8_t* payload, std::uint8_t length);
bool uds_frame_is_valid(const CanFrame& frame);
std::string describe_uds_frame(const CanFrame& frame);
UdsHandleResult handle_engine_uds_request(const CanFrame& request, const UdsEngineView& view, UdsSession& session);
CanFrame make_uds_session_request(std::uint8_t session);
CanFrame make_uds_read_did_request(std::uint16_t did);
CanFrame make_uds_read_dtc_request();
CanFrame make_uds_clear_dtc_request();

}  // namespace vtel
