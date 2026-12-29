#include "vtel/processing_node.hpp"

#include "vtel/can_frame.hpp"
#include "vtel/isobus.hpp"
#include "vtel/j1939.hpp"
#include "vtel/uds.hpp"

namespace vtel {
namespace {

TelemetryRecord make_record(const RawFrameRecord& raw,
                            const std::string& signal,
                            double value,
                            const std::string& unit,
                            const std::string& quality,
                            std::uint16_t sequence) {
    TelemetryRecord record;
    record.run_id = raw.run_id;
    record.source_id = raw.source_id;
    record.sequence = decimal_u64(sequence);
    record.simulation_time_ns = decimal_u64(raw.simulation_time_ns);
    record.signal = signal;
    record.value = value;
    record.unit = unit;
    record.quality = quality;
    record.provenance = "simulated";
    return record;
}

}  // namespace

void ProcessingNode::note_sequence(const RawFrameRecord& raw,
                                   DecodeQuality quality,
                                   std::uint16_t sequence,
                                   const std::string& reason,
                                   ProcessResult& result) {
    if (quality == DecodeQuality::Good) {
        const auto found = last_sequence_.find(raw.source_id);
        if (found != last_sequence_.end()) {
            const std::uint16_t expected = next_sequence(found->second);
            if (sequence != expected) {
                DiagnosticEvent event;
                event.run_id = raw.run_id;
                event.source_id = raw.source_id;
                event.simulation_time_ns = decimal_u64(raw.simulation_time_ns);
                event.event_type = "sequence_gap";
                event.detail = "expected " + std::to_string(expected) + " got " + std::to_string(sequence);
                result.events.push_back(event);
            }
        }
        last_sequence_[raw.source_id] = sequence;
        return;
    }

    DiagnosticEvent event;
    event.run_id = raw.run_id;
    event.source_id = raw.source_id;
    event.simulation_time_ns = decimal_u64(raw.simulation_time_ns);
    event.event_type = "invalid_frame";
    event.detail = reason;
    result.events.push_back(event);
}

ProcessResult ProcessingNode::process(const RawFrameRecord& raw) {
    ProcessResult result;

    if (raw.frame.id == kEngineEcuFrameId) {
        const DecodeResult decoded = decode_engine_ecu_frame(raw.frame);
        const std::string quality = decoded.quality == DecodeQuality::Good ? "good" : "invalid";
        note_sequence(raw, decoded.quality, decoded.signals.sequence, decoded.reason, result);
        const std::uint16_t sequence = decoded.signals.sequence;
        result.records.push_back(make_record(raw, "engine.rpm", decoded.signals.rpm, "rpm", quality, sequence));
        result.records.push_back(make_record(raw,
                                             "engine.coolant_temperature",
                                             static_cast<double>(decoded.signals.temperature_centi_deg_c) / 100.0,
                                             "degC",
                                             quality,
                                             sequence));
        result.records.push_back(make_record(raw,
                                             "engine.state",
                                             static_cast<double>(static_cast<std::uint8_t>(decoded.signals.state)),
                                             "state_id",
                                             quality,
                                             sequence));
        result.records.push_back(make_record(raw,
                                             "engine.fault_code",
                                             static_cast<double>(static_cast<std::uint8_t>(decoded.signals.fault)),
                                             "fault_code",
                                             quality,
                                             sequence));
        return result;
    }

    if (raw.frame.id == kTransmissionEcuFrameId) {
        const TransmissionDecodeResult decoded = decode_transmission_ecu_frame(raw.frame);
        const std::string quality = decoded.quality == DecodeQuality::Good ? "good" : "invalid";
        note_sequence(raw, decoded.quality, decoded.signals.sequence, decoded.reason, result);
        const std::uint16_t sequence = decoded.signals.sequence;
        result.records.push_back(make_record(raw, "transmission.gear", decoded.signals.gear, "gear", quality, sequence));
        result.records.push_back(make_record(raw, "transmission.rpm", decoded.signals.rpm, "rpm", quality, sequence));
        result.records.push_back(make_record(raw,
                                             "transmission.speed",
                                             static_cast<double>(decoded.signals.speed_centi_kph) / 100.0,
                                             "km/h",
                                             quality,
                                             sequence));
        result.records.push_back(make_record(raw,
                                             "transmission.state",
                                             static_cast<double>(static_cast<std::uint8_t>(decoded.signals.state)),
                                             "state_id",
                                             quality,
                                             sequence));
        return result;
    }

    if (raw.frame.id == kHydraulicEcuFrameId) {
        const HydraulicDecodeResult decoded = decode_hydraulic_ecu_frame(raw.frame);
        const std::string quality = decoded.quality == DecodeQuality::Good ? "good" : "invalid";
        note_sequence(raw, decoded.quality, decoded.signals.sequence, decoded.reason, result);
        const std::uint16_t sequence = decoded.signals.sequence;
        result.records.push_back(make_record(raw,
                                             "hydraulic.pressure",
                                             static_cast<double>(decoded.signals.pressure_centi_bar) / 100.0,
                                             "bar",
                                             quality,
                                             sequence));
        result.records.push_back(
            make_record(raw, "hydraulic.valve", decoded.signals.valve_permille, "permille", quality, sequence));
        result.records.push_back(make_record(raw,
                                             "hydraulic.state",
                                             static_cast<double>(static_cast<std::uint8_t>(decoded.signals.state)),
                                             "state_id",
                                             quality,
                                             sequence));
        return result;
    }

    if (raw.frame.id == kVehicleControlFrameId) {
        const VehicleControlDecodeResult decoded = decode_vehicle_control_frame(raw.frame);
        const std::string quality = decoded.quality == DecodeQuality::Good ? "good" : "invalid";
        note_sequence(raw, decoded.quality, decoded.signals.sequence, decoded.reason, result);
        const std::uint16_t sequence = decoded.signals.sequence;
        result.records.push_back(make_record(raw,
                                             "vcu.state",
                                             static_cast<double>(static_cast<std::uint8_t>(decoded.signals.state)),
                                             "state_id",
                                             quality,
                                             sequence));
        result.records.push_back(make_record(raw, "vcu.gear", decoded.signals.gear, "gear", quality, sequence));
        result.records.push_back(make_record(raw,
                                             "vcu.speed",
                                             static_cast<double>(decoded.signals.speed_centi_kph) / 100.0,
                                             "km/h",
                                             quality,
                                             sequence));
        return result;
    }

    if (j1939_frame_is_valid(raw.frame) || (raw.frame.format == FrameFormat::Extended &&
                                            decode_j1939_frame(raw.frame).id.pgn != 0 &&
                                            !isobus_frame_is_valid(raw.frame))) {
        const J1939DecodeResult decoded = decode_j1939_frame(raw.frame);
        const std::string quality = decoded.quality == DecodeQuality::Good ? "good" : "invalid";
        if (decoded.id.pgn == kJ1939PgnEngineStatus || raw.frame.format == FrameFormat::Extended) {
            if (decoded.quality != DecodeQuality::Good) {
                note_sequence(raw, decoded.quality, 0, decoded.reason, result);
                result.records.push_back(make_record(raw, "j1939.pgn", decoded.id.pgn, "pgn", quality, 0));
                return result;
            }
        }
        if (decoded.id.pgn == kJ1939PgnEngineStatus) {
            note_sequence(raw, decoded.quality, decoded.engine.sequence, decoded.reason, result);
            result.records.push_back(
                make_record(raw, "j1939.engine.rpm", decoded.engine.rpm, "rpm", quality, decoded.engine.sequence));
            result.records.push_back(make_record(raw,
                                                 "j1939.engine.coolant_temperature",
                                                 static_cast<double>(decoded.engine.temperature_centi_deg_c) / 100.0,
                                                 "degC",
                                                 quality,
                                                 decoded.engine.sequence));
            return result;
        }
        if (decoded.id.pgn == kJ1939PgnTransmissionStatus) {
            note_sequence(raw, decoded.quality, decoded.transmission.sequence, decoded.reason, result);
            result.records.push_back(make_record(
                raw, "j1939.transmission.gear", decoded.transmission.gear, "gear", quality, decoded.transmission.sequence));
            return result;
        }
        if (decoded.id.pgn == kJ1939PgnHydraulicStatus) {
            note_sequence(raw, decoded.quality, decoded.hydraulic.sequence, decoded.reason, result);
            result.records.push_back(make_record(raw,
                                                 "j1939.hydraulic.pressure",
                                                 static_cast<double>(decoded.hydraulic.pressure_centi_bar) / 100.0,
                                                 "bar",
                                                 quality,
                                                 decoded.hydraulic.sequence));
            return result;
        }
        if (decoded.id.pgn == kJ1939PgnVehicleControlStatus) {
            note_sequence(raw, decoded.quality, decoded.vehicle.sequence, decoded.reason, result);
            result.records.push_back(make_record(
                raw, "j1939.vcu.gear", decoded.vehicle.gear, "gear", quality, decoded.vehicle.sequence));
            return result;
        }
    }

    if (isobus_frame_is_valid(raw.frame) || raw.frame.format == FrameFormat::Extended) {
        const IsobusDecodeResult decoded = decode_isobus_frame(raw.frame);
        const std::string quality = decoded.quality == DecodeQuality::Good ? "good" : "invalid";
        if (decoded.quality != DecodeQuality::Good) {
            note_sequence(raw, decoded.quality, 0, decoded.reason, result);
            result.records.push_back(make_record(raw, "isobus.pgn", decoded.id.pgn, "pgn", quality, 0));
            return result;
        }
        if (decoded.id.pgn == kJ1939PgnAddressClaim) {
            result.records.push_back(make_record(
                raw, "isobus.claimed_address", decoded.id.source_address, "address", quality, 0));
            result.records.push_back(
                make_record(raw, "isobus.identity_number", decoded.name.identity_number, "id", quality, 0));
            return result;
        }
        note_sequence(raw, decoded.quality, decoded.implement.sequence, decoded.reason, result);
        result.records.push_back(make_record(raw,
                                             "isobus.implement_state",
                                             decoded.implement.implement_state,
                                             "state_id",
                                             quality,
                                             decoded.implement.sequence));
        result.records.push_back(make_record(raw,
                                             "isobus.pressure",
                                             static_cast<double>(decoded.implement.pressure_centi_bar) / 100.0,
                                             "bar",
                                             quality,
                                             decoded.implement.sequence));
        return result;
    }

    if (uds_frame_is_valid(raw.frame)) {
        const std::uint8_t sid = raw.frame.data[1];
        result.records.push_back(make_record(raw, "uds.service", sid, "sid", "good", 0));
        if (sid == kUdsNegativeResponse) {
            result.records.push_back(make_record(raw, "uds.nrc", raw.frame.data[3], "nrc", "good", 0));
            DiagnosticEvent event;
            event.run_id = raw.run_id;
            event.source_id = raw.source_id;
            event.simulation_time_ns = decimal_u64(raw.simulation_time_ns);
            event.event_type = "uds_negative_response";
            event.detail = describe_uds_frame(raw.frame);
            result.events.push_back(event);
        }
        if (sid == 0x59 && raw.frame.data[0] >= 7) {
            const std::uint32_t dtc = (static_cast<std::uint32_t>(raw.frame.data[4]) << 16u) |
                                      (static_cast<std::uint32_t>(raw.frame.data[5]) << 8u) | raw.frame.data[6];
            result.records.push_back(make_record(raw, "uds.dtc", dtc, "dtc", "good", 0));
        }
        return result;
    }

    DiagnosticEvent event;
    event.run_id = raw.run_id;
    event.source_id = raw.source_id;
    event.simulation_time_ns = decimal_u64(raw.simulation_time_ns);
    event.event_type = "invalid_frame";
    event.detail = "frame is outside the laboratory protocol contracts";
    result.events.push_back(event);
    return result;
}

void ProcessingNode::publish_live(const TelemetryRecord& record) {
    if (!live_connected_) {
        return;
    }
    if (live_.size() >= kLiveQueueCapacity) {
        ++live_drops_;
        return;
    }
    live_.push_back(record);
}

std::optional<TelemetryRecord> ProcessingNode::pop_live() {
    if (live_.empty()) {
        return std::nullopt;
    }
    TelemetryRecord record = live_.front();
    live_.pop_front();
    return record;
}

void ProcessingNode::disconnect_live() {
    live_connected_ = false;
    live_.clear();
}

void ProcessingNode::connect_live() {
    live_connected_ = true;
}

void ProcessingNode::reset() {
    live_.clear();
    live_drops_ = 0;
    last_sequence_.clear();
    live_connected_ = true;
}

}  // namespace vtel
