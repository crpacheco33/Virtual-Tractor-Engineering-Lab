#include "vtel/protocol_frames.hpp"

#include "vtel/isobus.hpp"
#include "vtel/j1939.hpp"
#include "vtel/uds.hpp"

#include <cstdio>

namespace vtel {

bool laboratory_frame_is_accepted(const CanFrame& frame) {
    if (educational_frame_is_valid(frame) || j1939_frame_is_valid(frame) || uds_frame_is_valid(frame) ||
        isobus_frame_is_valid(frame)) {
        return true;
    }
    return false;
}

std::string laboratory_frame_source_id(const CanFrame& frame) {
    if (frame.id == kEngineEcuFrameId) {
        return "engine-ecu-01";
    }
    if (frame.id == kTransmissionEcuFrameId) {
        return "transmission-ecu-01";
    }
    if (frame.id == kHydraulicEcuFrameId) {
        return "hydraulic-ecu-01";
    }
    if (frame.id == kVehicleControlFrameId) {
        return "vehicle-control-unit-01";
    }
    if (frame.id == kUdsEngineRequestId) {
        return "diagnostic-tester-01";
    }
    if (frame.id == kUdsEngineResponseId) {
        return "engine-ecu-01/uds";
    }
    if (frame.format == FrameFormat::Extended) {
        const J1939IdFields id = decode_j1939_id(frame.id);
        if (id.pgn == kJ1939PgnEngineStatus) {
            return "engine-ecu-01/j1939";
        }
        if (id.pgn == kJ1939PgnTransmissionStatus) {
            return "transmission-ecu-01/j1939";
        }
        if (id.pgn == kJ1939PgnHydraulicStatus) {
            return "hydraulic-ecu-01/j1939";
        }
        if (id.pgn == kJ1939PgnVehicleControlStatus) {
            return "vehicle-control-unit-01/j1939";
        }
        if (id.pgn == kJ1939PgnAddressClaim || id.pgn == kJ1939PgnImplementStatus) {
            return "isobus-implement-01";
        }
    }
    return "unknown-source";
}

std::string describe_laboratory_frame(const CanFrame& frame) {
    if (frame.id == kEngineEcuFrameId) {
        return "engine rpm/temperature";
    }
    if (frame.id == kTransmissionEcuFrameId) {
        const auto decoded = decode_transmission_ecu_frame(frame);
        return "gear " + std::to_string(decoded.signals.gear);
    }
    if (frame.id == kHydraulicEcuFrameId) {
        const auto decoded = decode_hydraulic_ecu_frame(frame);
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "pressure %.2f bar",
                      static_cast<double>(decoded.signals.pressure_centi_bar) / 100.0);
        return buffer;
    }
    if (frame.id == kVehicleControlFrameId) {
        const auto decoded = decode_vehicle_control_frame(frame);
        return "vcu gear " + std::to_string(decoded.signals.gear);
    }
    if (uds_frame_is_valid(frame)) {
        return describe_uds_frame(frame);
    }
    if (j1939_frame_is_valid(frame)) {
        const auto decoded = decode_j1939_frame(frame);
        char buffer[80];
        std::snprintf(buffer, sizeof(buffer), "J1939 PGN 0x%04X SA 0x%02X", decoded.id.pgn, decoded.id.source_address);
        return buffer;
    }
    if (isobus_frame_is_valid(frame)) {
        const auto decoded = decode_isobus_frame(frame);
        if (decoded.id.pgn == kJ1939PgnAddressClaim) {
            return "ISOBUS address claim";
        }
        return "ISOBUS implement status";
    }
    return "unrecognized frame";
}

}  // namespace vtel
