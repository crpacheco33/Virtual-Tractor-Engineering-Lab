#include "vtel/processing_node.hpp"

#include "vtel/can_frame.hpp"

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
