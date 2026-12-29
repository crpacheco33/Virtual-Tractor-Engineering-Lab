#include "vtel/uds.hpp"

#include <cstdio>

namespace vtel {
namespace {

constexpr double kRecoveryTempC = 100.0;

void write_u16_be(std::array<std::uint8_t, 8>& data, std::size_t offset, std::uint16_t value) {
    data[offset] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
    data[offset + 1] = static_cast<std::uint8_t>(value & 0xFFu);
}

std::uint16_t read_u16_be(const std::array<std::uint8_t, 8>& data, std::size_t offset) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(data[offset]) << 8u) | data[offset + 1]);
}

CanFrame negative_response(std::uint8_t sid, std::uint8_t nrc) {
    const std::uint8_t payload[3] = {kUdsNegativeResponse, sid, nrc};
    return encode_uds_single_frame(kUdsEngineResponseId, payload, 3);
}

std::uint32_t dtc_for_fault(EngineFaultCode fault) {
    if (fault == EngineFaultCode::OvertempWarning) {
        return kUdsDtcOvertempWarning;
    }
    if (fault == EngineFaultCode::OvertempCritical) {
        return kUdsDtcOvertempCritical;
    }
    if (fault == EngineFaultCode::SensorInvalid) {
        return kUdsDtcSensorInvalid;
    }
    return 0;
}

}  // namespace

CanFrame encode_uds_single_frame(std::uint32_t can_id, const std::uint8_t* payload, std::uint8_t length) {
    CanFrame frame;
    frame.id = can_id;
    frame.format = FrameFormat::Standard;
    frame.dlc = 8;
    if (payload == nullptr || length == 0 || length > 7) {
        return frame;
    }
    frame.data[0] = length;
    for (std::uint8_t i = 0; i < length; ++i) {
        frame.data[static_cast<std::size_t>(i) + 1] = payload[i];
    }
    return frame;
}

bool uds_frame_is_valid(const CanFrame& frame) {
    if (frame.format != FrameFormat::Standard) {
        return false;
    }
    if (frame.id != kUdsEngineRequestId && frame.id != kUdsEngineResponseId) {
        return false;
    }
    if (frame.dlc != 8) {
        return false;
    }
    const std::uint8_t pci = frame.data[0];
    const std::uint8_t length = static_cast<std::uint8_t>(pci & 0x0Fu);
    return (pci & 0xF0u) == 0 && length >= 1 && length <= 7;
}

std::string describe_uds_frame(const CanFrame& frame) {
    if (!uds_frame_is_valid(frame)) {
        return "invalid UDS frame";
    }
    const std::uint8_t sid = frame.data[1];
    char buffer[96];
    if (sid == kUdsNegativeResponse && frame.data[0] >= 3) {
        std::snprintf(buffer, sizeof(buffer), "UDS negative SID 0x%02X NRC 0x%02X", frame.data[2], frame.data[3]);
        return buffer;
    }
    if (sid == kUdsSidSessionControl) {
        return "UDS DiagnosticSessionControl request";
    }
    if (sid == 0x50) {
        return "UDS DiagnosticSessionControl response";
    }
    if (sid == kUdsSidReadDataByIdentifier) {
        return "UDS ReadDataByIdentifier request";
    }
    if (sid == 0x62) {
        return "UDS ReadDataByIdentifier response";
    }
    if (sid == kUdsSidReadDtcInformation) {
        return "UDS ReadDTCInformation request";
    }
    if (sid == 0x59) {
        return "UDS ReadDTCInformation response";
    }
    if (sid == kUdsSidClearDiagnosticInformation) {
        return "UDS ClearDiagnosticInformation request";
    }
    if (sid == 0x54) {
        return "UDS ClearDiagnosticInformation response";
    }
    std::snprintf(buffer, sizeof(buffer), "UDS SID 0x%02X", sid);
    return buffer;
}

UdsHandleResult handle_engine_uds_request(const CanFrame& request, const UdsEngineView& view, UdsSession& session) {
    UdsHandleResult result;
    if (request.id != kUdsEngineRequestId || !uds_frame_is_valid(request)) {
        return result;
    }
    result.handled = true;
    const std::uint8_t length = static_cast<std::uint8_t>(request.data[0] & 0x0Fu);
    const std::uint8_t sid = request.data[1];

    if (sid == kUdsSidSessionControl) {
        if (length != 2) {
            result.response = negative_response(sid, kUdsNrcIncorrectLength);
            result.summary = "session control rejected: incorrect length";
            return result;
        }
        const std::uint8_t requested = request.data[2];
        if (requested != kUdsSessionDefault && requested != kUdsSessionExtended) {
            result.response = negative_response(sid, kUdsNrcSubFunctionNotSupported);
            result.summary = "session control rejected: unsupported session";
            return result;
        }
        session.session = requested;
        const std::uint8_t payload[2] = {0x50, requested};
        result.response = encode_uds_single_frame(kUdsEngineResponseId, payload, 2);
        result.summary = requested == kUdsSessionExtended ? "extended diagnostic session" : "default diagnostic session";
        return result;
    }

    if (sid == kUdsSidReadDataByIdentifier) {
        if (length != 3) {
            result.response = negative_response(sid, kUdsNrcIncorrectLength);
            result.summary = "read DID rejected: incorrect length";
            return result;
        }
        const std::uint16_t did = read_u16_be(request.data, 2);
        CanFrame response;
        response.id = kUdsEngineResponseId;
        response.format = FrameFormat::Standard;
        response.dlc = 8;
        if (did == kUdsDidEngineRpm) {
            const std::uint8_t payload_length = 5;
            response.data[0] = payload_length;
            response.data[1] = 0x62;
            write_u16_be(response.data, 2, did);
            write_u16_be(response.data, 4, view.rpm);
            result.response = response;
            result.summary = "read engine rpm";
            return result;
        }
        if (did == kUdsDidCoolantTemperature) {
            response.data[0] = 5;
            response.data[1] = 0x62;
            write_u16_be(response.data, 2, did);
            write_u16_be(response.data, 4, static_cast<std::uint16_t>(view.temperature_centi_deg_c));
            result.response = response;
            result.summary = "read coolant temperature";
            return result;
        }
        if (did == kUdsDidEngineState) {
            const std::uint8_t payload[4] = {0x62, static_cast<std::uint8_t>(did >> 8u),
                                            static_cast<std::uint8_t>(did & 0xFFu),
                                            static_cast<std::uint8_t>(view.state)};
            result.response = encode_uds_single_frame(kUdsEngineResponseId, payload, 4);
            result.summary = "read engine state";
            return result;
        }
        if (did == kUdsDidEngineFault) {
            const std::uint8_t payload[4] = {0x62, static_cast<std::uint8_t>(did >> 8u),
                                            static_cast<std::uint8_t>(did & 0xFFu),
                                            static_cast<std::uint8_t>(view.fault)};
            result.response = encode_uds_single_frame(kUdsEngineResponseId, payload, 4);
            result.summary = "read engine fault";
            return result;
        }
        result.response = negative_response(sid, kUdsNrcRequestOutOfRange);
        result.summary = "read DID rejected: unknown identifier";
        return result;
    }

    if (sid == kUdsSidReadDtcInformation) {
        if (length != 3 || request.data[2] != 0x02) {
            result.response = negative_response(sid, length != 3 ? kUdsNrcIncorrectLength : kUdsNrcSubFunctionNotSupported);
            result.summary = "read DTC rejected";
            return result;
        }
        CanFrame response;
        response.id = kUdsEngineResponseId;
        response.format = FrameFormat::Standard;
        response.dlc = 8;
        response.data[1] = 0x59;
        response.data[2] = 0x02;
        response.data[3] = 0x09;
        const EngineFaultCode active_fault = view.fault_latched ? view.fault : view.fault;
        const std::uint32_t dtc = dtc_for_fault(active_fault);
        if (dtc == 0 || (!view.fault_latched && view.fault == EngineFaultCode::None)) {
            response.data[0] = 3;
            result.response = response;
            result.summary = "no stored diagnostic trouble code";
            return result;
        }
        response.data[0] = 7;
        response.data[4] = static_cast<std::uint8_t>((dtc >> 16u) & 0xFFu);
        response.data[5] = static_cast<std::uint8_t>((dtc >> 8u) & 0xFFu);
        response.data[6] = static_cast<std::uint8_t>(dtc & 0xFFu);
        response.data[7] = view.fault_latched ? 0x09 : 0x01;
        result.response = response;
        result.summary = view.fault_latched ? "latched diagnostic trouble code" : "active diagnostic trouble code";
        return result;
    }

    if (sid == kUdsSidClearDiagnosticInformation) {
        if (length != 4 || request.data[2] != 0xFF || request.data[3] != 0xFF || request.data[4] != 0xFF) {
            result.response = negative_response(sid, kUdsNrcIncorrectLength);
            result.summary = "clear DTC rejected: incorrect group";
            return result;
        }
        const bool recovered = view.sample_valid && view.temperature_c <= kRecoveryTempC;
        if (view.fault_latched && !recovered) {
            result.response = negative_response(sid, kUdsNrcConditionsNotCorrect);
            result.summary = "clear DTC rejected: fault remains latched";
            return result;
        }
        result.clear_requested = view.fault_latched && recovered;
        const std::uint8_t payload[1] = {0x54};
        result.response = encode_uds_single_frame(kUdsEngineResponseId, payload, 1);
        result.summary = result.clear_requested ? "diagnostic trouble code cleared" : "no latched diagnostic trouble code";
        return result;
    }

    result.response = negative_response(sid, kUdsNrcServiceNotSupported);
    result.summary = "unsupported diagnostic service";
    return result;
}

CanFrame make_uds_session_request(std::uint8_t session) {
    const std::uint8_t payload[2] = {kUdsSidSessionControl, session};
    return encode_uds_single_frame(kUdsEngineRequestId, payload, 2);
}

CanFrame make_uds_read_did_request(std::uint16_t did) {
    const std::uint8_t payload[3] = {kUdsSidReadDataByIdentifier, static_cast<std::uint8_t>(did >> 8u),
                                     static_cast<std::uint8_t>(did & 0xFFu)};
    return encode_uds_single_frame(kUdsEngineRequestId, payload, 3);
}

CanFrame make_uds_read_dtc_request() {
    const std::uint8_t payload[3] = {kUdsSidReadDtcInformation, 0x02, 0x09};
    return encode_uds_single_frame(kUdsEngineRequestId, payload, 3);
}

CanFrame make_uds_clear_dtc_request() {
    const std::uint8_t payload[4] = {kUdsSidClearDiagnosticInformation, 0xFF, 0xFF, 0xFF};
    return encode_uds_single_frame(kUdsEngineRequestId, payload, 4);
}

}  // namespace vtel
